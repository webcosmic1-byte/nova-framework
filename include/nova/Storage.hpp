#pragma once

// ============================================================
//  <nova/Storage.hpp> — poora Storage module ek include me
//
//      #include <nova/Storage.hpp>
//
//      nova::Storage::Disk disk("/var/www/storage");
//      disk.put("a.txt", "hello");
//
//      nova::Storage::S3Driver s3(cfg);          // S3-compatible
//      s3.putObject("a.txt", "hello");
//
//      nova::Storage::SignedUrl::build("https://cdn.example.com", "a.txt",
//                                      1893456000, "secret");
// ============================================================

#include <nova/Storage/Disk.hpp>
#include <nova/Storage/ImageInfo.hpp>
#include <nova/Storage/S3Driver.hpp>
#include <nova/Storage/SignedUrl.hpp>
#include <nova/Storage/StorageError.hpp>
#include <nova/Storage/Upload.hpp>
