#pragma once

// ============================================================
//  <nova/Xlsx.hpp> — poora XLSX module ek include me
//
//      #include <nova/Xlsx.hpp>
//
//      nova::Xlsx::Workbook book;
//      auto& s = book.addSheet("Sheet1");
//      s.setCell(0, 0, nova::Xlsx::Cell::fromString("hello"));
//      book.save("out.xlsx");
// ============================================================

#include <nova/Xlsx/Xlsx.hpp>
#include <nova/Xlsx/XlsxError.hpp>
