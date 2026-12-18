// Connector.c — standalone USB composite gadget "connector", trial.
// Exposes /proc/connector_in (blocking read, PC→phone) and
// /proc/connector_out (write, phone→PC). Writing "__detach__" to
// connector_out unregisters the driver so `rmmod Connector` works
// without reboot. On insmod: unbinds g1 (manual `echo "" > g1/UDC`
// needed to bind). On rmmod: rebinds g1. Bulk 512B HS endpoints.
// Fast path: 64 IN reqs, direct refill from complete, spinlock only.

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/kfifo.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/wait.h>
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/usb/composite.h>
#include <linux/usb/gadget.h>

#define DRV_NAME      "connector"
#define PROC_IN       "connector_in"
#define PROC_OUT      "connector_out"
#define CHUNK_SIZE    16384
#define FIFO_SIZE     (512 * 1024)
#define IN_REQS       64
#define OUT_REQS      64
#define UDC_CTRL_PATH "/config/usb_gadget/g1/UDC"
#define UDC_NAME      "musb-hdrc"
#define DETACH_MAGIC  "__detach__"

struct connector {
    struct usb_function  func;
    struct usb_ep       *in_ep;
    struct usb_ep       *out_ep;
    bool                 enabled;
    struct kfifo         in_fifo;
    spinlock_t           in_lock;
    struct usb_request  *in_reqs[IN_REQS];
    void                *in_raw[IN_REQS];
    struct kfifo         out_fifo;
    spinlock_t           out_lock;
    struct usb_request  *out_reqs[OUT_REQS];
    bool                 out_held[OUT_REQS];
    wait_queue_head_t    readq;
    struct usb_function_instance *fi;
};

static struct connector *g_conn;
static bool g_detached = false;

static void do_detach(void);
static int conn_composite_unbind(struct usb_composite_dev *cdev);

static struct usb_interface_descriptor conn_intf = {
    .bLength = USB_DT_INTERFACE_SIZE, .bDescriptorType = USB_DT_INTERFACE,
    .bNumEndpoints = 2, .bInterfaceClass = USB_CLASS_VENDOR_SPEC,
    .bInterfaceSubClass = 0xFF, .bInterfaceProtocol = 0xFF,
};
static struct usb_endpoint_descriptor conn_fs_in = {
    .bLength = USB_DT_ENDPOINT_SIZE, .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN | 1,
    .bmAttributes = USB_ENDPOINT_XFER_BULK, .wMaxPacketSize = cpu_to_le16(64),
};
static struct usb_endpoint_descriptor conn_fs_out = {
    .bLength = USB_DT_ENDPOINT_SIZE, .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_OUT | 2,
    .bmAttributes = USB_ENDPOINT_XFER_BULK, .wMaxPacketSize = cpu_to_le16(64),
};
static struct usb_endpoint_descriptor conn_hs_in = {
    .bLength = USB_DT_ENDPOINT_SIZE, .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes = USB_ENDPOINT_XFER_BULK, .wMaxPacketSize = cpu_to_le16(512),
};
static struct usb_endpoint_descriptor conn_hs_out = {
    .bLength = USB_DT_ENDPOINT_SIZE, .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_OUT,
    .bmAttributes = USB_ENDPOINT_XFER_BULK, .wMaxPacketSize = cpu_to_le16(512),
};
static struct usb_descriptor_header *conn_fs_descs[] = {
    (struct usb_descriptor_header *)&conn_intf,
    (struct usb_descriptor_header *)&conn_fs_in,
    (struct usb_descriptor_header *)&conn_fs_out, NULL,
};
static struct usb_descriptor_header *conn_hs_descs[] = {
    (struct usb_descriptor_header *)&conn_intf,
    (struct usb_descriptor_header *)&conn_hs_in,
    (struct usb_descriptor_header *)&conn_hs_out, NULL,
};
static struct usb_string conn_strings[] = {
    { 1, "connector" }, { 2, "USB test" }, { 3, "0001" }, { }
};
static struct usb_gadget_strings conn_stringtab = {
    .language = 0x0409, .strings = conn_strings,
};
static struct usb_gadget_strings *conn_strings_arr[] = { &conn_stringtab, NULL };
static struct usb_device_descriptor conn_device_desc = {
    .bLength = USB_DT_DEVICE_SIZE, .bDescriptorType = USB_DT_DEVICE,
    .bcdUSB = cpu_to_le16(0x0200),
    .bDeviceClass = USB_CLASS_MISC, .bDeviceSubClass = 0x02, .bDeviceProtocol = 0x01,
    .bMaxPacketSize0 = 64,
    .idVendor = cpu_to_le16(0x1d6b), .idProduct = cpu_to_le16(0x0104),
    .bcdDevice = cpu_to_le16(0x0100),
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

static struct usb_composite_driver conn_driver = {
    .name = DRV_NAME, .dev = &conn_device_desc,
    .strings = conn_strings_arr, .max_speed = USB_SPEED_HIGH,
    .unbind = conn_composite_unbind,
};

// function:conn_in_complete — IN done; refill from fifo and re-queue immediately. calls: kfifo_out, usb_ep_queue.
static void conn_in_complete(struct usb_ep *ep, struct usb_request *req) {
    struct connector *c = g_conn;
    unsigned long flags;
    unsigned int n;
    if (!c || !c->enabled) { req->context = NULL; return; }
    spin_lock_irqsave(&c->in_lock, flags);
    n = kfifo_out(&c->in_fifo, req->buf, CHUNK_SIZE);
    if (n == 0) {
        req->context = NULL;
        spin_unlock_irqrestore(&c->in_lock, flags);
        return;
    }
    spin_unlock_irqrestore(&c->in_lock, flags);
    req->length = n;
    usb_ep_queue(ep, req, GFP_ATOMIC);
}

// function:conn_out_complete — OUT got bytes; if fifo has room copy+requeue immediately, else hold data in req->buf until reader drains. calls: kfifo_avail, kfifo_in, wake_up_interruptible, usb_ep_queue.
static void conn_out_complete(struct usb_ep *ep, struct usb_request *req) {
    unsigned long flags;
    struct connector *c = g_conn;
    bool can_queue = false;
    bool pushed = false;
    int i;
    if (!c) return;
    if (req->status != 0 || req->actual == 0) {
        if (c->enabled) {
            req->length = CHUNK_SIZE;
            usb_ep_queue(ep, req, GFP_ATOMIC);
        }
        return;
    }

    spin_lock_irqsave(&c->out_lock, flags);
    if (kfifo_avail(&c->out_fifo) >= req->actual) {
        kfifo_in(&c->out_fifo, req->buf, req->actual);
        can_queue = true;
        pushed = true;
    } else {
        for (i = 0; i < OUT_REQS; i++) {
            if (c->out_reqs[i] == req) { c->out_held[i] = true; break; }
        }
    }
    spin_unlock_irqrestore(&c->out_lock, flags);

    if (pushed) wake_up_interruptible(&c->readq);
    if (can_queue && c->enabled) {
        req->length = CHUNK_SIZE;
        usb_ep_queue(ep, req, GFP_ATOMIC);
    }
}

// function:conn_in_read — blocking read from out_fifo until data or disable. calls: wait_event_interruptible, kfifo_out, copy_to_user.
static ssize_t conn_in_read(struct file *f, char __user *buf, size_t cnt, loff_t *ppos) {
    unsigned long flags;
    unsigned int n;
    char *tmp;
    struct connector *c = g_conn;
    int ret;
    if (!c) return -ENODEV;
    if (cnt == 0) return 0;
    if (cnt > CHUNK_SIZE) cnt = CHUNK_SIZE;
    ret = wait_event_interruptible(c->readq,
            kfifo_len(&c->out_fifo) > 0 || !c->enabled);
    if (ret) return ret;
    if (!c->enabled) return 0;
    tmp = kmalloc(cnt, GFP_KERNEL);
    if (!tmp) return -ENOMEM;
    spin_lock_irqsave(&c->out_lock, flags);
    {
        struct usb_request *to_arm[OUT_REQS];
        int n_arm = 0, j;
        for (j = 0; j < OUT_REQS; j++) {
            struct usb_request *r;
            if (!c->out_held[j]) continue;
            r = c->out_reqs[j];
            if (!r) { c->out_held[j] = false; continue; }
            if (r->actual == 0 || kfifo_avail(&c->out_fifo) >= r->actual) {
                if (r->actual > 0) kfifo_in(&c->out_fifo, r->buf, r->actual);
                c->out_held[j] = false;
                to_arm[n_arm++] = r;
            }
        }
        n = kfifo_out(&c->out_fifo, tmp, cnt);
        spin_unlock_irqrestore(&c->out_lock, flags);
        for (j = 0; j < n_arm; j++) {
            to_arm[j]->length = CHUNK_SIZE;
            usb_ep_queue(c->out_ep, to_arm[j], GFP_KERNEL);
        }
    }
    if (n == 0) { kfree(tmp); return 0; }
    if (copy_to_user(buf, tmp, n)) { kfree(tmp); return -EFAULT; }
    kfree(tmp);
    return n;
}

// function:conn_out_write — writes to in_fifo, immediately queues idle IN requests, returns. "__detach__" unregisters driver. calls: kmalloc, copy_from_user, kfifo_in, usb_ep_queue, do_detach.
static ssize_t conn_out_write(struct file *f, const char __user *buf, size_t cnt, loff_t *ppos) {
    char *tmp;
    unsigned int n;
    unsigned long flags;
    size_t check_len;
    int i;
    struct connector *c = g_conn;
    if (!c) return -ENODEV;
    if (cnt == 0) return 0;
    if (cnt > CHUNK_SIZE) cnt = CHUNK_SIZE;
    tmp = kmalloc(cnt, GFP_KERNEL);
    if (!tmp) return -ENOMEM;
    if (copy_from_user(tmp, buf, cnt)) { kfree(tmp); return -EFAULT; }

    check_len = cnt;
    while (check_len > 0 && (tmp[check_len-1] == '\n' || tmp[check_len-1] == '\r')) check_len--;
    if (check_len == sizeof(DETACH_MAGIC) - 1 && memcmp(tmp, DETACH_MAGIC, check_len) == 0) {
        kfree(tmp);
        pr_info(DRV_NAME ": detach requested\n");
        c->enabled = false;
        wake_up_interruptible_all(&c->readq);
        do_detach();
        g_detached = true;
        pr_info(DRV_NAME ": detached, rmmod Connector now works\n");
        return cnt;
    }

    spin_lock_irqsave(&c->in_lock, flags);
    n = kfifo_in(&c->in_fifo, tmp, cnt);
    for (i = 0; i < IN_REQS; i++) {
        struct usb_request *r = c->in_reqs[i];
        unsigned int m;
        if (!r || r->context) continue;
        m = kfifo_out(&c->in_fifo, r->buf, CHUNK_SIZE);
        if (m == 0) break;
        r->length = m;
        r->context = c;
        if (usb_ep_queue(c->in_ep, r, GFP_ATOMIC) < 0) { r->context = NULL; break; }
    }
    spin_unlock_irqrestore(&c->in_lock, flags);
    kfree(tmp);
    return n;
}

static const struct file_operations conn_in_fops = {
    .owner = THIS_MODULE, .read = conn_in_read,
};
static const struct file_operations conn_out_fops = {
    .owner = THIS_MODULE, .write = conn_out_write,
};

// function:conn_set_alt — alt 0, sets ep->desc, enables eps, allocates requests, arms OUT. calls: usb_ep_enable, usb_ep_alloc_request, usb_ep_queue.
static int conn_set_alt(struct usb_function *f, unsigned iface, unsigned alt) {
    struct connector *c = container_of(f, struct connector, func);
    int i, ret;
    if (alt != 0) return -EINVAL;
    if (c->enabled) return 0;
    ret = config_ep_by_speed(f->config->cdev->gadget, f, c->in_ep);
    if (ret) return ret;
    ret = config_ep_by_speed(f->config->cdev->gadget, f, c->out_ep);
    if (ret) { c->in_ep->desc = NULL; c->out_ep->desc = NULL; return ret; }
    ret = usb_ep_enable(c->in_ep);
    if (ret) return ret;
    ret = usb_ep_enable(c->out_ep);
    if (ret) { usb_ep_disable(c->in_ep); return ret; }
    for (i = 0; i < IN_REQS; i++) {
        struct usb_request *r = usb_ep_alloc_request(c->in_ep, GFP_ATOMIC);
        void *raw;
        if (!r) break;
        raw = kmalloc(CHUNK_SIZE + 512, GFP_ATOMIC);
        if (!raw) { usb_ep_free_request(c->in_ep, r); break; }
        r->buf = (void *)(((unsigned long)raw + 511UL) & ~511UL);
        c->in_raw[i] = raw;
        r->length = 0; r->context = NULL; r->complete = conn_in_complete;
        c->in_reqs[i] = r;
    }
    for (i = 0; i < OUT_REQS; i++) {
        struct usb_request *r = usb_ep_alloc_request(c->out_ep, GFP_ATOMIC);
        if (!r) break;
        r->buf = kmalloc(CHUNK_SIZE, GFP_ATOMIC);
        if (!r->buf) { usb_ep_free_request(c->out_ep, r); break; }
        r->length = CHUNK_SIZE; r->complete = conn_out_complete;
        c->out_reqs[i] = r;
    }
    for (i = 0; i < OUT_REQS; i++) c->out_held[i] = false;
    c->enabled = true;
    for (i = 0; i < OUT_REQS; i++)
        if (c->out_reqs[i]) usb_ep_queue(c->out_ep, c->out_reqs[i], GFP_ATOMIC);
    pr_info(DRV_NAME ": endpoints enabled\n");
    return 0;
}

// function:conn_disable — disable eps, wake readers, free every request. calls: usb_ep_disable, wake_up_interruptible_all, usb_ep_free_request.
static void conn_disable(struct usb_function *f) {
    struct connector *c = container_of(f, struct connector, func);
    int i;
    c->enabled = false;
    wake_up_interruptible_all(&c->readq);
    if (c->in_ep)  usb_ep_disable(c->in_ep);
    if (c->out_ep) usb_ep_disable(c->out_ep);
    if (c->in_ep)  c->in_ep->desc  = NULL;
    if (c->out_ep) c->out_ep->desc = NULL;
    for (i = 0; i < IN_REQS; i++) if (c->in_reqs[i]) {
        kfree(c->in_raw[i]);
        c->in_raw[i] = NULL;
        usb_ep_free_request(c->in_ep, c->in_reqs[i]);
        c->in_reqs[i] = NULL;
    }
    for (i = 0; i < OUT_REQS; i++) if (c->out_reqs[i]) {
        kfree(c->out_reqs[i]->buf);
        usb_ep_free_request(c->out_ep, c->out_reqs[i]);
        c->out_reqs[i] = NULL;
    }
}

// function:conn_func_bind — autoconfigs endpoints, assigns descriptors. calls: usb_interface_id, usb_ep_autoconfig, usb_assign_descriptors.
static int conn_func_bind(struct usb_configuration *cfg, struct usb_function *f) {
    struct connector *c = container_of(f, struct connector, func);
    int id, ret;
    id = usb_interface_id(cfg, f);
    if (id < 0) return id;
    conn_intf.bInterfaceNumber = id;
    c->in_ep  = usb_ep_autoconfig(cfg->cdev->gadget, &conn_fs_in);
    if (!c->in_ep) return -ENODEV;
    c->out_ep = usb_ep_autoconfig(cfg->cdev->gadget, &conn_fs_out);
    if (!c->out_ep) return -ENODEV;
    conn_hs_in.bEndpointAddress  = conn_fs_in.bEndpointAddress;
    conn_hs_out.bEndpointAddress = conn_fs_out.bEndpointAddress;
    ret = usb_assign_descriptors(f, conn_fs_descs, conn_hs_descs, NULL, NULL);
    if (ret) return ret;
    pr_info(DRV_NAME ": function bound, in=%s out=%s\n", c->in_ep->name, c->out_ep->name);
    return 0;
}

// function:conn_func_unbind — frees descriptors. calls: usb_free_all_descriptors.
static void conn_func_unbind(struct usb_configuration *cfg, struct usb_function *f) {
    usb_free_all_descriptors(f);
}

// function:conn_free — frees fifos, releases function instance, frees struct. calls: kfifo_free, usb_put_function_instance, kfree.
static void conn_free(struct usb_function *f) {
    struct connector *c = container_of(f, struct connector, func);
    kfifo_free(&c->in_fifo);
    kfifo_free(&c->out_fifo);
    if (g_conn == c) g_conn = NULL;
    if (c->fi) { usb_put_function_instance(c->fi); c->fi = NULL; }
    kfree(c);
}

// function:conn_free_inst — frees function instance. calls: kfree.
static void conn_free_inst(struct usb_function_instance *fi) { kfree(fi); }

// function:conn_alloc_inst — allocates function instance. calls: kzalloc.
static struct usb_function_instance *conn_alloc_inst(void) {
    struct usb_function_instance *fi = kzalloc(sizeof(*fi), GFP_KERNEL);
    if (!fi) return ERR_PTR(-ENOMEM);
    fi->free_func_inst = conn_free_inst;
    return fi;
}

// function:conn_alloc — allocates connector + fifos, wires ops. calls: kzalloc, kfifo_alloc, spin_lock_init, init_waitqueue_head.
static struct usb_function *conn_alloc(struct usb_function_instance *fi) {
    struct connector *c;
    int ret;
    c = kzalloc(sizeof(*c), GFP_KERNEL);
    if (!c) return ERR_PTR(-ENOMEM);
    c->fi = fi;
    spin_lock_init(&c->in_lock);
    spin_lock_init(&c->out_lock);
    init_waitqueue_head(&c->readq);
    ret = kfifo_alloc(&c->in_fifo, FIFO_SIZE, GFP_KERNEL);
    if (ret) { kfree(c); return ERR_PTR(ret); }
    ret = kfifo_alloc(&c->out_fifo, FIFO_SIZE, GFP_KERNEL);
    if (ret) { kfifo_free(&c->in_fifo); kfree(c); return ERR_PTR(ret); }
    c->func.name      = "connector";
    c->func.bind      = conn_func_bind;
    c->func.unbind    = conn_func_unbind;
    c->func.set_alt   = conn_set_alt;
    c->func.disable   = conn_disable;
    c->func.free_func = conn_free;
    g_conn = c;
    return &c->func;
}

static struct usb_function_driver connector_func_drv = {
    .name = "connector", .mod = THIS_MODULE,
    .alloc_inst = conn_alloc_inst, .alloc_func = conn_alloc,
};
MODULE_ALIAS("usbfunc:connector");

// function:conn_bind_config — composite bind: pulls function, adds to config. calls: usb_get_function_instance, usb_get_function, usb_add_function.
static int conn_bind_config(struct usb_configuration *cfg) {
    struct usb_function_instance *fi;
    struct usb_function *f;
    int ret;
    fi = usb_get_function_instance("connector");
    if (IS_ERR(fi)) return PTR_ERR(fi);
    f = usb_get_function(fi);
    if (IS_ERR(f)) { usb_put_function_instance(fi); return PTR_ERR(f); }
    ret = usb_add_function(cfg, f);
    if (ret < 0) { usb_put_function(f); usb_put_function_instance(fi); }
    return ret;
}

static struct usb_configuration conn_config = {
    .label = "connector", .bConfigurationValue = 1,
    .bmAttributes = USB_CONFIG_ATT_ONE | USB_CONFIG_ATT_SELFPOWER,
    .MaxPower = 500,
};

// function:conn_composite_bind — composite bind: adds config. calls: usb_add_config.
static int conn_composite_bind(struct usb_composite_dev *cdev) {
    return usb_add_config(cdev, &conn_config, conn_bind_config);
}

// function:conn_composite_unbind — releases function instance refcount so rmmod works. calls: usb_put_function_instance.
static int conn_composite_unbind(struct usb_composite_dev *cdev) {
    struct connector *c = g_conn;
    if (c && c->fi) {
        usb_put_function_instance(c->fi);
        c->fi = NULL;
    }
    return 0;
}

// function:do_detach — unregisters composite + function driver so rmmod works. calls: usb_composite_unregister, usb_function_unregister.
static void do_detach(void) {
    usb_composite_unregister(&conn_driver);
    usb_function_unregister(&connector_func_drv);
}

// function:udc_write — writes to g1 UDC file; empty writes "\n" to trigger store. calls: filp_open, kernel_write, filp_close.
static int udc_write(const char *val) {
    struct file *fp;
    int ret;
    size_t len = strlen(val);
    fp = filp_open(UDC_CTRL_PATH, O_WRONLY, 0);
    if (IS_ERR(fp)) return PTR_ERR(fp);
    if (len == 0) ret = kernel_write(fp, "\n", 1, &fp->f_pos);
    else          ret = kernel_write(fp, val, len, &fp->f_pos);
    filp_close(fp, NULL);
    if (ret < 0) return ret;
    return 0;
}

// function:connector_init — unbind g1, register + probe, create two proc files. calls: udc_write, usb_function_register, usb_composite_probe, proc_create.
static int __init connector_init(void) {
    int ret;
    pr_info(DRV_NAME ": init\n");
    ret = udc_write("");
    if (ret) { pr_err(DRV_NAME ": unbind g1 failed %d\n", ret); return ret; }
    msleep(200);
    ret = usb_function_register(&connector_func_drv);
    if (ret) { pr_err(DRV_NAME ": usb_function_register %d\n", ret); goto rebind; }
    conn_driver.bind = conn_composite_bind;
    ret = usb_composite_probe(&conn_driver);
    if (ret) {
        pr_err(DRV_NAME ": usb_composite_probe %d\n", ret);
        usb_function_unregister(&connector_func_drv);
        goto rebind;
    }
    if (!proc_create(PROC_IN, 0444, NULL, &conn_in_fops)) {
        pr_err(DRV_NAME ": proc_create IN failed\n");
        do_detach(); ret = -ENOMEM; goto rebind;
    }
    if (!proc_create(PROC_OUT, 0222, NULL, &conn_out_fops)) {
        pr_err(DRV_NAME ": proc_create OUT failed\n");
        remove_proc_entry(PROC_IN, NULL);
        do_detach(); ret = -ENOMEM; goto rebind;
    }
    g_detached = false;
    pr_info(DRV_NAME ": loaded, /proc/%s + /proc/%s ready\n", PROC_IN, PROC_OUT);
    return 0;
rebind:
    udc_write(UDC_NAME);
    return ret;
}

// function:connector_exit — remove proc, unregister if not detached, rebind g1. calls: remove_proc_entry, do_detach, udc_write.
static void __exit connector_exit(void) {
    remove_proc_entry(PROC_IN, NULL);
    remove_proc_entry(PROC_OUT, NULL);
    if (!g_detached) do_detach();
    msleep(200);
    udc_write(UDC_NAME);
    pr_info(DRV_NAME ": unloaded, g1 rebound\n");
}

module_init(connector_init);
module_exit(connector_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("pro");
MODULE_DESCRIPTION("standalone USB gadget, /proc/connector_in/out raw bridge");