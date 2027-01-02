#pragma once

// ============================================================
//  nova::Live::CoreCompat — extras ka ek hi entry point core ke liye
//
//  Extras (Upload/Pagination/Url/Lazy/Authorize/Testing) ko core ke
//  Component/handleUpdate/renderComponentHtml chahiye. Wo asli core
//  header (<nova/Live/Component.hpp>) aa jaye to wahi use hota hai;
//  na ho to CoreStub.hpp ka fallback.
//
//  Merge ke baad: NOVA_LIVE_EXTRAS_HAVE_CORE 1 ho jata hai aur
//  CoreStub bilkul include nahi hota — kuch change karne ki zaroorat
//  nahi.
// ============================================================

#if __has_include(<nova/Live/Component.hpp>)

#include <nova/Live/Component.hpp>
#if __has_include(<nova/Live.hpp>)
#include <nova/Live.hpp>
#endif
#define NOVA_LIVE_EXTRAS_HAVE_CORE 1

#else

#include <nova/Live/CoreStub.hpp>
#define NOVA_LIVE_EXTRAS_HAVE_CORE 0

#endif
