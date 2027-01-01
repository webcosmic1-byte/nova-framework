# Xlsx — .xlsx (Excel) padhna / likhna (Section K, chunk 4)

Header: `#include <nova/Xlsx.hpp>` (ya `#include <nova/Xlsx/Xlsx.hpp>`)

Namespace `nova::Xlsx` me teen cheezein hain: `Cell`, `Sheet`, `Workbook`.
Andar se repo ka hi `nova::Zip` + `nova::Xml` (aur CSV ke liye `nova::Csv`) use
hota hai — koi third-party library nahi, koi network nahi.

Likhi hui file Excel / LibreOffice / openpyxl me khul jaati hai (minimal par
valid OOXML parts: content types, rels, workbook, worksheets, sharedStrings, styles).

```cpp
#include <nova/Xlsx.hpp>

nova::Xlsx::Workbook book;
auto& sales = book.addSheet("Sales");
sales.setCell(0, 0, nova::Xlsx::Cell::fromString("Ram"));
sales.setCell(0, 1, nova::Xlsx::Cell::fromNumber(1200));
sales.setCell(1, 1, nova::Xlsx::Cell::fromFormula("SUM(B1:B1)", 1200));
book.save("sales.xlsx");

nova::Xlsx::Workbook back = nova::Xlsx::Workbook::loadFile("sales.xlsx");
back.sheet("Sales").getCell(0, 1).toNumber();   // 1200
```

**Row aur column index 0-based hain** (Excel UI 1-based hota hai — dhyan rakho).

---

## 1. `Cell`

| Cheez | Matlab |
|---|---|
| `Type type` | `Empty`, `String`, `Number`, `Bool`, `Formula` |
| `std::string value` | String ka text, ya Formula ka expression (bina `=`) |
| `double numeric` | Number ki value, ya Formula ka cached result |
| `bool boolean` | Bool ki value |

| Factory | Kya banta hai |
|---|---|
| `Cell::fromString("Ram")` | text cell (sharedStrings me jata hai) |
| `Cell::fromNumber(1200.5)` | number cell |
| `Cell::fromBool(true)` | boolean cell |
| `Cell::fromFormula("SUM(B1:B3)", 2150)` | formula + uska cached result |
| `Cell::empty()` | khaali cell |

| Method | Matlab |
|---|---|
| `isEmpty()` / `isString()` / `isNumber()` / `isBool()` / `isFormula()` | type check |
| `toString()` | padhne layak text — Number/Formula me `%.15g`, Bool me `TRUE`/`FALSE` |
| `toNumber()` | Number/Formula ki value, warna `0.0` |

`fromFormula` me `=` dena optional hai (`"=SUM(A1:A2)"` bhi chalega, hata diya jata hai).

---

## 2. `Sheet`

| Member / Method | Matlab |
|---|---|
| `std::string name` | sheet ka naam |
| `std::vector<std::vector<Cell>> rows` | seedha grid (`rows[row][column]`) |
| `rowCount()` / `columnCount()` | kitni row / sabse lambi row ki lambai |
| `setCell(row, column, cell)` | grid apne aap bada ho jata hai (0-based) |
| `getCell(row, column)` | bahar ho to khaali `Cell` |
| `appendRow(vector<Cell>)` / `appendRow(vector<string>)` | ek row jodo |
| `clear()` | sab hata do |
| `static fromCsv(csv, sheetName = "Sheet1")` | CSV -> Sheet (sab cell `String`) |
| `toCsv()` | Sheet -> CSV text (har row ke baad `\n`) |
| `static columnName(i)` | `0 -> "A"`, `25 -> "Z"`, `26 -> "AA"` |
| `static columnIndex("AA")` | `"AA" -> 26`, galat ho to `-1` |

CSV me type nahi hota, isliye `fromCsv` saare cell **String** banata hai
(`"20"` number nahi banta). Number chahiye to `Cell::fromNumber` se khud daalo.

---

## 3. `Workbook`

| Method | Matlab |
|---|---|
| `addSheet(name)` | naya sheet (`Sheet&`); duplicate/khali naam -> `XlsxError` |
| `sheet(name)` | mila nahi to `XlsxError` |
| `sheetAt(i)` | index se |
| `sheetIndex(name)` | `-1` = nahi hai |
| `hasSheet(name)` | true/false |
| `sheetCount()` / `sheets()` | ginti / poora vector |
| `setCell(sheetName, row, col, cell)` | sheet ke naam se seedha |
| `getCell(sheetName, row, col)` | wahi se padho |
| `bytes()` | `.xlsx` ke bytes (zip) |
| `save(path)` | file par likho |
| `static load(bytes)` / `static loadFile(path)` | wapas padho |

Galat input (zip nahi hai, `xl/workbook.xml` nahi mila) par `nova::Xlsx::XlsxError`
(`std::runtime_error`) throw hota hai.

---

## 4. Likhne/padhne ka detail

- **Cell types jo file me jate hain**: String (`t="s"`, sharedStrings index),
  Number (`t="n"`), Bool (`t="b"`), Formula (`<f>expr</f><v>cached</v>`),
  khaali cell chhod di jati hai. Khaali row bhi skip hoti hai.
- **Shared strings** ek hi baar likhi jaati hain (dedupe), `<t xml:space="preserve">`.
- **XML escaping** hoti hai (`&`, `<`, `>`, `"`), control characters space ban jate hain.
- **Styles**: ek minimal `styles.xml` (1 font Calibri 11, 2 fill, 1 border,
  1 cellXfs) — sab cell style 0 use karte hain.
- **Padhte waqt**: `xl/workbook.xml` se sheet ke naam + `r:id`, `xl/_rels/workbook.xml.rels`
  se target file, `xl/sharedStrings.xml` se strings. Sheet XML me `t="s"` / `t="b"` /
  `t="str"` / `t="inlineStr"` / `t="e"` / default number, aur `<f>` formula ke liye.
  Cell ka `r="B3"` ref hota hai to usi se row/column nikalte hain, warna sequence.
  Namespace prefix (`x:workbook`) aur missing `r` attribute bhi chalte hain.

---

## 5. Kya support NAHI hai (honest list)

- **Formatting nahi**: font colour/bold/size, number format, alignment, border,
  conditional formatting, merged cells, column width, freeze panes — kuch bhi
  likha/padha nahi jata (sab cell style 0).
- **Formulas ka evaluation nahi** — sirf expression aur uska cached value.
  Cache `0` ho to reader `0` dikhayega (Excel dobara calculate kar leta hai).
- **Shared strings ke rich text runs** padhte waqt jod diye jate hain, runs ka
  formatting nahi bachta.
- **Date/time cells nahi** — dates serial number (number) hi rehte hain.
- **Charts, images, pivot tables, comments, hyperlinks, defined names,
  data validation, autofilter, tables, macros (.xlsm), protection** — kuch nahi.
- **`t="str"` wale formula result** ko String cell ki tarah padha jata hai
  (formula expression kho jata hai) — ye jaan-boojh kar simplify kiya gaya hai.
- **Inline strings** padhe jate hain (`inlineStr`), par likhte waqt hamesha
  sharedStrings use hoti hain.
- **`.xls` (purani binary Excel) nahi**, **`.ods` nahi** — sirf `.xlsx`.
- Column limit 16384 (Excel jaisa) — `columnIndex` isse aage `-1` deta hai.
- Poori file memory me banti hai (streaming writer nahi) — bahut badi sheet
  (lakhon rows) ke liye ye API theek nahi.

---

## 6. Test

`tests/Media/MediaKitTest.cpp` — workbook likhta hai (string/number/bool/formula,
2 sheets, duplicate string), zip ke andar ke parts check karta hai, wapas load
karke values compare karta hai, file save -> `loadFile`, ek "foreign" (haath se
bani) zip jisme `inlineStr` + missing `r` attribute hai, aur CSV/column-name
helpers. Sab offline.
