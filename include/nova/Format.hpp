#pragma once

// ============================================================
//  <nova/Format.hpp> — ek hi include me poora Data Formats module
//
//      #include <nova/Format.hpp>
//      auto rows  = nova::Csv::parse(text);
//      auto cfg   = nova::Toml::parse(text);
//      auto yaml  = nova::Yaml::parse(text);
//      auto xml   = nova::Xml::parse(text);
//      auto html  = nova::HtmlParser::parse(text);
//      auto uri   = nova::Uri::parse("https://example.com/a?x=1");
//      auto gz    = nova::Gzip::compress(text);
// ============================================================

#include <nova/Format/Csv.hpp>
#include <nova/Format/Diff.hpp>
#include <nova/Format/FormatError.hpp>
#include <nova/Format/Gzip.hpp>
#include <nova/Format/HtmlParser.hpp>
#include <nova/Format/Ini.hpp>
#include <nova/Format/Mime.hpp>
#include <nova/Format/Protobuf.hpp>
#include <nova/Format/QueryString.hpp>
#include <nova/Format/Sql.hpp>
#include <nova/Format/Tar.hpp>
#include <nova/Format/Toml.hpp>
#include <nova/Format/Uri.hpp>
#include <nova/Format/Xml.hpp>
#include <nova/Format/Yaml.hpp>
#include <nova/Format/Zip.hpp>
