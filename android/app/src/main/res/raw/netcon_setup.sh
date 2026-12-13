#!/bin/sh
# setup.sh
# One-shot netcon setup for Android (run as root).
# Usage: sh setup.sh <authkey> <peer_hostname>

if [ -z "$1" ]; then
    echo "Usage: $0 <authkey>"
    exit 1
fi

AUTHKEY="$1"
SOCKET="/data/admin/NetCon/tailscaled.sock"
STATE="/data/admin/NetCon/tailscaled.state"
TAILSCALED="/data/admin/daemons/tailscaled"
TAILSCALE="/data/admin/daemons/tailscale"

echo "Setting up netcon on Android..."
mkdir -p /data/admin/NetCon
mkdir -p /data/admin/Configuration/NetCon
echo "$AUTHKEY" > /data/admin/NetCon/authkey
chmod 600 /data/admin/NetCon/authkey

if pgrep -f "tailscaled" > /dev/null; then
    echo "tailscaled already running."
else
    echo "Starting tailscaled..."
    "$TAILSCALED" --tun=tailscale0 --state="$STATE" --socket="$SOCKET" --port=41641 > /data/admin/NetCon/tailscaled.log 2>&1 &
    sleep 2
fi

echo "Authenticating..."
"$TAILSCALE" --socket="$SOCKET" up --accept-dns=false --hostname="netcon-phone" --authkey="file:/data/admin/NetCon/authkey" || true

MY_HOST="netcon-phone"
PEER_HOST="netcon-pc"

cat > /data/admin/Configuration/NetCon/config.txt <<EOF
peerHost=$PEER_HOST
port=7777
name=$MY_HOST
EOF

echo "Config written. Ready."