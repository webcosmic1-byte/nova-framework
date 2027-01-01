#pragma once

// ============================================================
//  <nova/App.hpp> — app infrastructure (Section K, chunk 6) ek include me
//
//      #include <nova/App.hpp>
//
//      nova::Container  — dependency injection (bind/singleton/instance/make)
//      nova::Plugin     — dynamic library plugin registry (dlopen/LoadLibrary)
//      nova::DevServer  — file watch + debounce + SSE hot reload
//      nova::Admin      — model description se CRUD admin panel
//
//  Docs: docs/container.md, docs/plugin.md, docs/devserver.md, docs/admin.md
// ============================================================

#include <nova/Admin.hpp>
#include <nova/Container.hpp>
#include <nova/DevServer.hpp>
#include <nova/Plugin.hpp>
