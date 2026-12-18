// NameMap.h: declares AppName, ToUid, ToGid.
// Used by main.cc and ApplyMeta.cc.
#pragma once
#include <string>
#include <sys/types.h>
bool AppName(const std::string& uidText, std::string& name);
bool ToUid(const std::string& field, const std::string& appName, uid_t& out);
bool ToGid(const std::string& field, const std::string& appName, gid_t& out);