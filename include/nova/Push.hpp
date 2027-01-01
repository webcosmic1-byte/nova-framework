#pragma once

// ============================================================
//  <nova/Push.hpp> — push notification module ek include me
//
//      #include <nova/Push.hpp>
//
//      nova::Push::FcmConfig fcm;
//      fcm.projectId = "my-app"; fcm.bearerToken = "ya29.xxx";
//
//      nova::Push::PushClient push(std::make_shared<nova::Push::FcmPushProvider>(fcm));
//      nova::Push::PushMessage msg;
//      msg.token = "device-token"; msg.title = "Hello"; msg.body = "Namaste!";
//      push.send(msg);
//
//  Detail docs: docs/push.md
// ============================================================

#include <nova/Push/Push.hpp>
