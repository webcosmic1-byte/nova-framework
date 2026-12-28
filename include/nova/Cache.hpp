#pragma once

// ============================================================
//  <nova/Cache.hpp> — poora Cache module ek include me
//
//      #include <nova/Cache.hpp>
//      nova::Cache cache;                       // memory
//      cache.put("name", nova::Json("Nova"), 60);
//      cache.get("name").asString();            // "Nova"
// ============================================================

#include <nova/Cache/Cache.hpp>
#include <nova/Cache/CacheDriver.hpp>
#include <nova/Cache/FileCache.hpp>
#include <nova/Cache/MemoryCache.hpp>
