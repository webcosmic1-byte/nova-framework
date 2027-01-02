#pragma once

// ============================================================
//  <nova/Ffmpeg.hpp> — nova::Ffmpeg ka poora module ek include me
//
//      #include <nova/Ffmpeg.hpp>
//
//  ffmpeg / ffprobe ka wrapper — sab kuch nova::Process ke upar:
//
//      nova::Ffmpeg::Command   — fluent argv builder (-i, -c:v, -crf, ...)
//      nova::Ffmpeg::Filters   — filtergraph string builder (scale, fps, ...)
//      nova::Ffmpeg::probe()   — ffprobe JSON -> MediaInfo
//      nova::Ffmpeg::Job       — background run + progress + cancel
//      nova::Ffmpeg::FfmpegError — fail hone par
//      nova::Ffmpeg::setRunner — test seam (ffmpeg install kiye bina test)
//
//  ffmpeg khud is library me nahi aata — system me install hona chahiye
//  (docs/ffmpeg-core.md me per-OS steps hain). available() batata hai
//  ki binary PATH me hai ya nahi.
// ============================================================

#include <nova/Ffmpeg/Error.hpp>
#include <nova/Ffmpeg/Filters.hpp>
#include <nova/Ffmpeg/Probe.hpp>
#include <nova/Ffmpeg/Command.hpp>
#include <nova/Ffmpeg/Job.hpp>

#include <nova/Ffmpeg/Ops.hpp>
