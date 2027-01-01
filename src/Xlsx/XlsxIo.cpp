// ============================================================
//  nova::Xlsx — .xlsx save / load (Zip + Xml ke upar)
// ============================================================

#include <nova/Xlsx/Xlsx.hpp>

#include <nova/File/FileSystem.hpp>
#include <nova/Format/Xml.hpp>
#include <nova/Format/Zip.hpp>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace nova {
namespace Xlsx {

namespace {

// ------------------------------------------------------------
//  chhote helpers
// ------------------------------------------------------------

std::string xmlEscape(const std::string& text, bool attribute = false)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += attribute ? "&quot;" : "\""; break;
        default:
            if (c < 0x20 && c != '\n' && c != '\t') {
                out += ' ';   // XML me control characters nahi chalte
            } else {
                out += static_cast<char>(c);
            }
            break;
        }
    }
    return out;
}

std::string numText(double value)
{
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.15g", value);
    return std::string(buffer);
}

// "r:id" -> "id" (namespace prefix hata do)
std::string localName(const std::string& name)
{
    const std::size_t colon = name.find(':');
    if (colon == std::string::npos) return name;
    return name.substr(colon + 1);
}

const XmlNode* findChild(const XmlNode& node, const std::string& name)
{
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        if (localName(node.children[i].name) == name) return &node.children[i];
    }
    return nullptr;
}

std::vector<const XmlNode*> findChildren(const XmlNode& node, const std::string& name)
{
    std::vector<const XmlNode*> out;
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        if (localName(node.children[i].name) == name) out.push_back(&node.children[i]);
    }
    return out;
}

std::string attributeByLocalName(const XmlNode& node, const std::string& name)
{
    for (std::size_t i = 0; i < node.attributes.size(); ++i) {
        if (localName(node.attributes[i].first) == name) return node.attributes[i].second;
    }
    return std::string();
}

const std::string* findEntry(const std::vector<Zip::Entry>& entries, const std::string& name)
{
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].name == name) return &entries[i].data;
    }
    return nullptr;
}

// "B3" -> column 1, row 2 (dono 0-based). Galat ho to false.
bool parseCellRef(const std::string& ref, int& row, int& column)
{
    std::size_t pos = 0;
    std::string letters;
    while (pos < ref.size() && ((ref[pos] >= 'A' && ref[pos] <= 'Z') || (ref[pos] >= 'a' && ref[pos] <= 'z'))) {
        letters += ref[pos];
        ++pos;
    }
    std::string digits;
    while (pos < ref.size() && ref[pos] >= '0' && ref[pos] <= '9') {
        digits += ref[pos];
        ++pos;
    }
    if (letters.empty() || digits.empty()) return false;
    const int col = Sheet::columnIndex(letters);
    if (col < 0) return false;
    column = col;
    row = std::atoi(digits.c_str()) - 1;
    return row >= 0;
}

// ------------------------------------------------------------
//  write
// ------------------------------------------------------------

const char* const kMainNs = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
const char* const kRelNs = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

std::string buildContentTypes(int sheetCount)
{
    std::string xml;
    xml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    xml += "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">";
    xml += "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>";
    xml += "<Default Extension=\"xml\" ContentType=\"application/xml\"/>";
    xml += "<Override PartName=\"/xl/workbook.xml\" "
           "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>";
    for (int i = 0; i < sheetCount; ++i) {
        xml += "<Override PartName=\"/xl/worksheets/sheet" + std::to_string(i + 1) +
               ".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
    }
    xml += "<Override PartName=\"/xl/sharedStrings.xml\" "
           "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml\"/>";
    xml += "<Override PartName=\"/xl/styles.xml\" "
           "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>";
    xml += "</Types>";
    return xml;
}

std::string buildRootRels()
{
    std::string xml;
    xml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    xml += "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    xml += "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/"
           "officeDocument\" Target=\"xl/workbook.xml\"/>";
    xml += "</Relationships>";
    return xml;
}

std::string buildWorkbook(const std::vector<Sheet>& sheets)
{
    std::string xml;
    xml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    xml += std::string("<workbook xmlns=\"") + kMainNs + "\" xmlns:r=\"" + kRelNs + "\">";
    xml += "<sheets>";
    for (std::size_t i = 0; i < sheets.size(); ++i) {
        xml += "<sheet name=\"" + xmlEscape(sheets[i].name, true) + "\" sheetId=\"" + std::to_string(i + 1) +
               "\" r:id=\"rId" + std::to_string(i + 1) + "\"/>";
    }
    xml += "</sheets></workbook>";
    return xml;
}

std::string buildWorkbookRels(int sheetCount)
{
    std::string xml;
    xml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    xml += "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    for (int i = 0; i < sheetCount; ++i) {
        xml += "<Relationship Id=\"rId" + std::to_string(i + 1) +
               "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" "
               "Target=\"worksheets/sheet" +
               std::to_string(i + 1) + ".xml\"/>";
    }
    xml += "<Relationship Id=\"rId" + std::to_string(sheetCount + 1) +
           "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/sharedStrings\" "
           "Target=\"sharedStrings.xml\"/>";
    xml += "<Relationship Id=\"rId" + std::to_string(sheetCount + 2) +
           "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" "
           "Target=\"styles.xml\"/>";
    xml += "</Relationships>";
    return xml;
}

std::string buildStyles()
{
    std::string xml;
    xml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    xml += std::string("<styleSheet xmlns=\"") + kMainNs + "\">";
    xml += "<fonts count=\"1\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>";
    xml += "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill>"
           "<fill><patternFill patternType=\"gray125\"/></fill></fills>";
    xml += "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>";
    xml += "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>";
    xml += "<cellXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/></cellXfs>";
    xml += "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>";
    xml += "</styleSheet>";
    return xml;
}

std::string buildSharedStrings(const std::vector<std::string>& strings)
{
    std::string xml;
    xml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    xml += std::string("<sst xmlns=\"") + kMainNs + "\" count=\"" + std::to_string(strings.size()) +
           "\" uniqueCount=\"" + std::to_string(strings.size()) + "\">";
    for (std::size_t i = 0; i < strings.size(); ++i) {
        xml += "<si><t xml:space=\"preserve\">" + xmlEscape(strings[i]) + "</t></si>";
    }
    xml += "</sst>";
    return xml;
}

std::string buildSheet(const Sheet& sheet, const std::map<std::string, int>& sharedIndex)
{
    std::string xml;
    xml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    xml += std::string("<worksheet xmlns=\"") + kMainNs + "\"><sheetData>";

    for (std::size_t r = 0; r < sheet.rows.size(); ++r) {
        const std::vector<Cell>& line = sheet.rows[r];
        bool hasCell = false;
        for (std::size_t c = 0; c < line.size(); ++c) {
            if (!line[c].isEmpty()) {
                hasCell = true;
                break;
            }
        }
        if (!hasCell) continue;

        xml += "<row r=\"" + std::to_string(r + 1) + "\">";
        for (std::size_t c = 0; c < line.size(); ++c) {
            const Cell& cell = line[c];
            if (cell.isEmpty()) continue;
            const std::string ref = Sheet::columnName(static_cast<int>(c)) + std::to_string(r + 1);
            switch (cell.type) {
            case Cell::Type::String: {
                const std::map<std::string, int>::const_iterator it = sharedIndex.find(cell.value);
                const int index = it == sharedIndex.end() ? 0 : it->second;
                xml += "<c r=\"" + ref + "\" t=\"s\"><v>" + std::to_string(index) + "</v></c>";
                break;
            }
            case Cell::Type::Number:
                xml += "<c r=\"" + ref + "\" t=\"n\"><v>" + numText(cell.numeric) + "</v></c>";
                break;
            case Cell::Type::Bool:
                xml += "<c r=\"" + ref + "\" t=\"b\"><v>" + std::string(cell.boolean ? "1" : "0") + "</v></c>";
                break;
            case Cell::Type::Formula:
                xml += "<c r=\"" + ref + "\"><f>" + xmlEscape(cell.value) + "</f><v>" + numText(cell.numeric) +
                       "</v></c>";
                break;
            case Cell::Type::Empty:
                break;
            }
        }
        xml += "</row>";
    }

    xml += "</sheetData></worksheet>";
    return xml;
}

// ------------------------------------------------------------
//  read
// ------------------------------------------------------------

std::string resolveTarget(const std::string& target)
{
    std::string path = target;
    if (!path.empty() && path[0] == '/') {
        path.erase(0, 1);   // absolute package path
    } else {
        path = "xl/" + path;
    }
    return path;
}

} // namespace

// ------------------------------------------------------------
//  Workbook::bytes / save
// ------------------------------------------------------------

std::string Workbook::bytes() const
{
    if (sheets_.empty()) throw XlsxError("Workbook::bytes: workbook me ek bhi sheet nahi hai");

    // shared strings banao (order fix rahe isliye map + vector dono)
    std::vector<std::string> strings;
    std::map<std::string, int> sharedIndex;
    for (std::size_t s = 0; s < sheets_.size(); ++s) {
        for (std::size_t r = 0; r < sheets_[s].rows.size(); ++r) {
            for (std::size_t c = 0; c < sheets_[s].rows[r].size(); ++c) {
                const Cell& cell = sheets_[s].rows[r][c];
                if (cell.type != Cell::Type::String) continue;
                if (sharedIndex.find(cell.value) != sharedIndex.end()) continue;
                sharedIndex[cell.value] = static_cast<int>(strings.size());
                strings.push_back(cell.value);
            }
        }
    }

    std::vector<Zip::Entry> entries;
    entries.push_back(Zip::Entry{"[Content_Types].xml", buildContentTypes(sheetCount())});
    entries.push_back(Zip::Entry{"_rels/.rels", buildRootRels()});
    entries.push_back(Zip::Entry{"xl/workbook.xml", buildWorkbook(sheets_)});
    entries.push_back(Zip::Entry{"xl/_rels/workbook.xml.rels", buildWorkbookRels(sheetCount())});
    for (std::size_t s = 0; s < sheets_.size(); ++s) {
        entries.push_back(Zip::Entry{"xl/worksheets/sheet" + std::to_string(s + 1) + ".xml",
                                     buildSheet(sheets_[s], sharedIndex)});
    }
    entries.push_back(Zip::Entry{"xl/sharedStrings.xml", buildSharedStrings(strings)});
    entries.push_back(Zip::Entry{"xl/styles.xml", buildStyles()});
    return Zip::writeBytes(entries);
}

bool Workbook::save(const std::string& path) const
{
    const std::string data = bytes();
    FileSystem::writeBytes(path, data.data(), data.size());
    return true;
}

// ------------------------------------------------------------
//  Workbook::load
// ------------------------------------------------------------

Workbook Workbook::load(const std::string& bytes)
{
    std::vector<Zip::Entry> entries;
    try {
        entries = Zip::readBytes(bytes);
    } catch (const std::exception& e) {
        throw XlsxError(std::string("Workbook::load: ye .xlsx (zip) nahi lagta — ") + e.what());
    }

    const std::string* workbookXml = findEntry(entries, "xl/workbook.xml");
    if (workbookXml == nullptr) throw XlsxError("Workbook::load: xl/workbook.xml nahi mila");

    const XmlNode root = Xml::parse(*workbookXml);

    // ---- sheet ke naam + r:id ----
    struct SheetRef {
        std::string name;
        std::string relId;
    };
    std::vector<SheetRef> sheetRefs;
    const XmlNode* sheetsNode = findChild(root, "sheets");
    if (sheetsNode != nullptr) {
        const std::vector<const XmlNode*> sheetNodes = findChildren(*sheetsNode, "sheet");
        for (std::size_t i = 0; i < sheetNodes.size(); ++i) {
            SheetRef ref;
            ref.name = attributeByLocalName(*sheetNodes[i], "name");
            ref.relId = attributeByLocalName(*sheetNodes[i], "id");
            sheetRefs.push_back(ref);
        }
    }
    if (sheetRefs.empty()) throw XlsxError("Workbook::load: workbook.xml me koi sheet nahi mila");

    // ---- rels: rId -> target ----
    std::map<std::string, std::string> relTargets;
    const std::string* relsXml = findEntry(entries, "xl/_rels/workbook.xml.rels");
    if (relsXml != nullptr) {
        const XmlNode relsRoot = Xml::parse(*relsXml);
        const std::vector<const XmlNode*> relNodes = findChildren(relsRoot, "Relationship");
        for (std::size_t i = 0; i < relNodes.size(); ++i) {
            const std::string id = attributeByLocalName(*relNodes[i], "Id");
            const std::string target = attributeByLocalName(*relNodes[i], "Target");
            if (!id.empty() && !target.empty()) relTargets[id] = target;
        }
    }

    // ---- shared strings ----
    std::vector<std::string> sharedStrings;
    const std::string* sharedXml = findEntry(entries, "xl/sharedStrings.xml");
    if (sharedXml != nullptr) {
        const XmlNode sharedRoot = Xml::parse(*sharedXml);
        const std::vector<const XmlNode*> items = findChildren(sharedRoot, "si");
        for (std::size_t i = 0; i < items.size(); ++i) sharedStrings.push_back(items[i]->innerText());
    }

    // ---- har sheet ----
    Workbook book;
    for (std::size_t i = 0; i < sheetRefs.size(); ++i) {
        Sheet sheet(sheetRefs[i].name);

        std::string path;
        const std::map<std::string, std::string>::const_iterator it = relTargets.find(sheetRefs[i].relId);
        if (it != relTargets.end()) {
            path = resolveTarget(it->second);
        } else {
            path = "xl/worksheets/sheet" + std::to_string(i + 1) + ".xml";
        }

        const std::string* sheetXml = findEntry(entries, path);
        if (sheetXml == nullptr) {
            // kuch writers Target me poora path dete hain — ek baar naam se bhi dhoondho
            sheetXml = findEntry(entries, "xl/worksheets/sheet" + std::to_string(i + 1) + ".xml");
        }
        if (sheetXml == nullptr) {
            book.sheets_.push_back(sheet);
            continue;
        }

        const XmlNode sheetRoot = Xml::parse(*sheetXml);
        const XmlNode* sheetData = findChild(sheetRoot, "sheetData");
        if (sheetData != nullptr) {
            int rowFallback = 0;
            const std::vector<const XmlNode*> rowNodes = findChildren(*sheetData, "row");
            for (std::size_t r = 0; r < rowNodes.size(); ++r) {
                int rowIndex = rowFallback;
                const std::string rowAttr = attributeByLocalName(*rowNodes[r], "r");
                if (!rowAttr.empty()) rowIndex = std::atoi(rowAttr.c_str()) - 1;
                if (rowIndex < 0) rowIndex = 0;
                rowFallback = rowIndex + 1;

                int colFallback = 0;
                const std::vector<const XmlNode*> cellNodes = findChildren(*rowNodes[r], "c");
                for (std::size_t c = 0; c < cellNodes.size(); ++c) {
                    const XmlNode& node = *cellNodes[c];
                    int row = rowIndex;
                    int column = colFallback;
                    const std::string ref = attributeByLocalName(node, "r");
                    if (!ref.empty()) {
                        int parsedRow = 0;
                        int parsedCol = 0;
                        if (parseCellRef(ref, parsedRow, parsedCol)) {
                            row = parsedRow;
                            column = parsedCol;
                        }
                    }
                    colFallback = column + 1;

                    const std::string type = attributeByLocalName(node, "t");
                    const XmlNode* valueNode = findChild(node, "v");
                    const XmlNode* formulaNode = findChild(node, "f");
                    const std::string valueText = valueNode != nullptr ? valueNode->innerText() : std::string();

                    Cell cell;
                    if (formulaNode != nullptr) {
                        const std::string expr = formulaNode->innerText();
                        double cached = 0.0;
                        if (!valueText.empty()) cached = std::atof(valueText.c_str());
                        if (type == "str") {
                            cell = Cell::fromString(valueText);
                            cell.value = valueText;
                        } else {
                            cell = Cell::fromFormula(expr, cached);
                        }
                    } else if (type == "s") {
                        const int index = valueText.empty() ? -1 : std::atoi(valueText.c_str());
                        if (index >= 0 && static_cast<std::size_t>(index) < sharedStrings.size()) {
                            cell = Cell::fromString(sharedStrings[static_cast<std::size_t>(index)]);
                        }
                    } else if (type == "b") {
                        cell = Cell::fromBool(valueText == "1" || valueText == "true" || valueText == "TRUE");
                    } else if (type == "inlineStr") {
                        const XmlNode* isNode = findChild(node, "is");
                        cell = Cell::fromString(isNode != nullptr ? isNode->innerText() : valueText);
                    } else if (type == "e") {
                        cell = Cell::fromString(valueText);   // error value (#DIV/0!) text ki tarah
                    } else if (!valueText.empty()) {
                        cell = Cell::fromNumber(std::atof(valueText.c_str()));
                    }

                    if (!cell.isEmpty()) sheet.setCell(row, column, cell);
                }
            }
        }
        book.sheets_.push_back(sheet);
    }
    return book;
}

Workbook Workbook::loadFile(const std::string& path)
{
    const std::vector<std::uint8_t> data = FileSystem::readBytes(path);
    return load(std::string(data.begin(), data.end()));
}

} // namespace Xlsx
} // namespace nova
