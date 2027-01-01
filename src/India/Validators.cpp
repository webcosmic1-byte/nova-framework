// ============================================================
//  nova::India — Indian document validators (implementation)
// ============================================================

#include <nova/India/Validators.hpp>

#include <cctype>
#include <cstdint>
#include <string>

namespace nova {

namespace {

bool isDigitChar(char ch)
{
    return ch >= '0' && ch <= '9';
}

bool isUpperAlpha(char ch)
{
    return ch >= 'A' && ch <= 'Z';
}

bool isUpperAlnum(char ch)
{
    return isUpperAlpha(ch) || isDigitChar(ch);
}

// GSTIN checksum ke liye base-36 value (0-9 -> 0..9, A-Z -> 10..35)
int base36Value(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'A' && ch <= 'Z') {
        return ch - 'A' + 10;
    }
    return -1;
}

char base36Char(int value)
{
    static const char* const kChars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (value < 0 || value > 35) {
        return '0';
    }
    return kChars[value];
}

// ---- Verhoeff tables (Aadhaar checksum) ----
const int kVerhoeffD[10][10] = {
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9},
        {1, 2, 3, 4, 0, 6, 7, 8, 9, 5},
        {2, 3, 4, 0, 1, 7, 8, 9, 5, 6},
        {3, 4, 0, 1, 2, 8, 9, 5, 6, 7},
        {4, 0, 1, 2, 3, 9, 5, 6, 7, 8},
        {5, 9, 8, 7, 6, 0, 4, 3, 2, 1},
        {6, 5, 9, 8, 7, 1, 0, 4, 3, 2},
        {7, 6, 5, 9, 8, 2, 1, 0, 4, 3},
        {8, 7, 6, 5, 9, 3, 2, 1, 0, 4},
        {9, 8, 7, 6, 5, 4, 3, 2, 1, 0}};

const int kVerhoeffP[8][10] = {
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9},
        {1, 5, 7, 6, 2, 8, 3, 0, 9, 4},
        {5, 8, 0, 3, 7, 9, 6, 1, 4, 2},
        {8, 9, 1, 6, 0, 4, 3, 5, 2, 7},
        {9, 4, 5, 3, 1, 2, 6, 8, 7, 0},
        {4, 2, 8, 6, 5, 7, 3, 9, 0, 1},
        {2, 7, 9, 3, 8, 0, 6, 4, 1, 5},
        {7, 0, 4, 6, 9, 1, 3, 2, 5, 8}};

// digits ke liye Verhoeff checksum (0 = sahi)
int verhoeffChecksum(const std::string& digits)
{
    int checksum = 0;
    const std::size_t length = digits.size();
    for (std::size_t i = 0; i < length; ++i) {
        const int digit = digits[length - 1 - i] - '0';
        checksum = kVerhoeffD[checksum][kVerhoeffP[i % 8][digit]];
    }
    return checksum;
}

// ---- GST state code -> naam ----
struct StateEntry {
    const char* code;
    const char* name;
};

const StateEntry kGstStates[] = {
        {"01", "Jammu and Kashmir"}, {"02", "Himachal Pradesh"},  {"03", "Punjab"},
        {"04", "Chandigarh"},        {"05", "Uttarakhand"},       {"06", "Haryana"},
        {"07", "Delhi"},             {"08", "Rajasthan"},         {"09", "Uttar Pradesh"},
        {"10", "Bihar"},             {"11", "Sikkim"},            {"12", "Arunachal Pradesh"},
        {"13", "Nagaland"},          {"14", "Manipur"},           {"15", "Mizoram"},
        {"16", "Tripura"},           {"17", "Meghalaya"},         {"18", "Assam"},
        {"19", "West Bengal"},       {"20", "Jharkhand"},         {"21", "Odisha"},
        {"22", "Chhattisgarh"},      {"23", "Madhya Pradesh"},    {"24", "Gujarat"},
        {"25", "Daman and Diu"},     {"26", "Dadra and Nagar Haveli"},
        {"27", "Maharashtra"},       {"28", "Andhra Pradesh (old)"},
        {"29", "Karnataka"},         {"30", "Goa"},               {"31", "Lakshadweep"},
        {"32", "Kerala"},            {"33", "Tamil Nadu"},        {"34", "Puducherry"},
        {"35", "Andaman and Nicobar Islands"},
        {"36", "Telangana"},         {"37", "Andhra Pradesh"},    {"38", "Ladakh"},
        {"97", "Other Territory"},   {"99", "Centre Jurisdiction"}};

// ---- vehicle registration ka state code -> naam ----
const StateEntry kVehicleStates[] = {
        {"AN", "Andaman and Nicobar Islands"}, {"AP", "Andhra Pradesh"},
        {"AR", "Arunachal Pradesh"},           {"AS", "Assam"},
        {"BR", "Bihar"},                       {"CG", "Chhattisgarh"},
        {"CH", "Chandigarh"},                  {"DD", "Daman and Diu"},
        {"DL", "Delhi"},                       {"DN", "Dadra and Nagar Haveli"},
        {"GA", "Goa"},                         {"GJ", "Gujarat"},
        {"HP", "Himachal Pradesh"},            {"HR", "Haryana"},
        {"JH", "Jharkhand"},                   {"JK", "Jammu and Kashmir"},
        {"KA", "Karnataka"},                   {"KL", "Kerala"},
        {"LA", "Ladakh"},                      {"LD", "Lakshadweep"},
        {"MH", "Maharashtra"},                 {"ML", "Meghalaya"},
        {"MN", "Manipur"},                     {"MP", "Madhya Pradesh"},
        {"MZ", "Mizoram"},                     {"NL", "Nagaland"},
        {"OD", "Odisha"},                      {"OR", "Odisha (old)"},
        {"PB", "Punjab"},                      {"PY", "Puducherry"},
        {"RJ", "Rajasthan"},                   {"SK", "Sikkim"},
        {"TG", "Telangana (old)"},             {"TN", "Tamil Nadu"},
        {"TR", "Tripura"},                     {"TS", "Telangana"},
        {"UA", "Uttarakhand (old)"},           {"UK", "Uttarakhand"},
        {"UP", "Uttar Pradesh"},               {"WB", "West Bengal"}};

// aage/peeche ka space hata do, andar ka space aur case waisa hi (UPI ke liye)
std::string trimText(std::string_view text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

template <std::size_t N>
const char* lookupState(const StateEntry (&table)[N], const std::string& code)
{
    for (std::size_t i = 0; i < N; ++i) {
        if (code == table[i].code) {
            return table[i].name;
        }
    }
    return nullptr;
}

} // namespace

// ---- helpers ----

std::string India::normalize(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (const char raw : text) {
        const unsigned char ch = static_cast<unsigned char>(raw);
        if (std::isspace(ch) != 0 || ch == '-' || ch == '_' || ch == '.') {
            continue;   // andar ke space/hyphen ignore
        }
        out.push_back(static_cast<char>(std::toupper(ch)));
    }
    return out;
}

// ---- PIN code ----

India::Validation India::checkPin(std::string_view pin)
{
    const std::string value = normalize(pin);
    if (value.size() != 6) {
        return {false, "PIN 6 digit ka hona chahiye"};
    }
    for (const char ch : value) {
        if (!isDigitChar(ch)) {
            return {false, "PIN me sirf digit chahiye"};
        }
    }
    if (value[0] == '0') {
        return {false, "PIN ka pehla digit 1-9 hona chahiye"};
    }
    return {true, ""};
}

bool India::isValidPin(std::string_view pin)
{
    return checkPin(pin).ok;
}

// ---- GSTIN ----

char India::gstCheckDigit(std::string_view first14)
{
    const std::string value = normalize(first14);
    if (value.size() != 14) {
        return '0';
    }
    int sum = 0;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const int digit = base36Value(value[i]);
        if (digit < 0) {
            return '0';
        }
        const int factor = (i % 2 == 0) ? 1 : 2;
        int addend = digit * factor;
        // base-36 me digit-sum: addend = addend/36 + addend%36
        addend = (addend / 36) + (addend % 36);
        sum += addend;
    }
    const int remainder = sum % 36;
    const int check = (36 - remainder) % 36;
    return base36Char(check);
}

India::Validation India::checkGstin(std::string_view gstin)
{
    const std::string value = normalize(gstin);
    if (value.size() != 15) {
        return {false, "GSTIN 15 character ka hona chahiye"};
    }
    for (const char ch : value) {
        if (!isUpperAlnum(ch)) {
            return {false, "GSTIN me sirf A-Z aur 0-9 chahiye"};
        }
    }
    const std::string stateCode = value.substr(0, 2);
    if (!isValidGstStateCode(stateCode)) {
        return {false, "GST state code '" + stateCode + "' galat hai"};
    }
    const std::string pan = value.substr(2, 10);
    const Validation panCheck = checkPan(pan);
    if (!panCheck.ok) {
        return {false, "GSTIN ka PAN hissa galat hai: " + panCheck.reason};
    }
    if (value[13] != 'Z') {
        return {false, "GSTIN ka 14th character 'Z' hona chahiye"};
    }
    const char expected = gstCheckDigit(value.substr(0, 14));
    if (value[14] != expected) {
        return {false, std::string("checksum galat hai (expected ") + expected + ")"};
    }
    return {true, ""};
}

bool India::isValidGstin(std::string_view gstin)
{
    return checkGstin(gstin).ok;
}

std::string India::gstStateCode(std::string_view gstin)
{
    const std::string value = normalize(gstin);
    if (value.size() < 2) {
        return "";
    }
    const std::string code = value.substr(0, 2);
    return isValidGstStateCode(code) ? code : "";
}

bool India::isValidGstStateCode(std::string_view code)
{
    const std::string value = normalize(code);
    if (value.size() != 2 || !isDigitChar(value[0]) || !isDigitChar(value[1])) {
        return false;
    }
    return lookupState(kGstStates, value) != nullptr;
}

std::string India::stateNameFromGstCode(std::string_view code)
{
    const std::string value = normalize(code);
    if (value.size() == 1) {
        // "7" -> "07"
        const std::string padded = "0" + value;
        const char* name = lookupState(kGstStates, padded);
        return name == nullptr ? "" : name;
    }
    const char* name = lookupState(kGstStates, value);
    return name == nullptr ? "" : name;
}

std::string India::stateNameFromGstCode(int code)
{
    if (code < 0 || code > 99) {
        return "";
    }
    std::string text = std::to_string(code);
    if (text.size() == 1) {
        text = "0" + text;
    }
    const char* name = lookupState(kGstStates, text);
    return name == nullptr ? "" : name;
}

// ---- PAN ----

India::Validation India::checkPan(std::string_view pan)
{
    const std::string value = normalize(pan);
    if (value.size() != 10) {
        return {false, "PAN 10 character ka hona chahiye"};
    }
    for (std::size_t i = 0; i < 5; ++i) {
        if (!isUpperAlpha(value[i])) {
            return {false, "PAN ke pehle 5 character letter hone chahiye"};
        }
    }
    for (std::size_t i = 5; i < 9; ++i) {
        if (!isDigitChar(value[i])) {
            return {false, "PAN ke beech ke 4 character digit hone chahiye"};
        }
    }
    if (!isUpperAlpha(value[9])) {
        return {false, "PAN ka aakhri character letter hona chahiye"};
    }
    if (panTypeName(value[3]).empty()) {
        return {false, std::string("PAN ka 4th character '") + value[3] + "' galat type hai"};
    }
    return {true, ""};
}

bool India::isValidPan(std::string_view pan)
{
    return checkPan(pan).ok;
}

std::string India::panTypeName(char fourthChar)
{
    switch (std::toupper(static_cast<unsigned char>(fourthChar))) {
    case 'A': return "Association of Persons";
    case 'B': return "Body of Individuals";
    case 'C': return "Company";
    case 'F': return "Firm / LLP";
    case 'G': return "Government";
    case 'H': return "Hindu Undivided Family";
    case 'J': return "Artificial Juridical Person";
    case 'L': return "Local Authority";
    case 'P': return "Individual";
    case 'T': return "Trust";
    default: return "";
    }
}

// ---- IFSC ----

India::Validation India::checkIfsc(std::string_view ifsc)
{
    const std::string value = normalize(ifsc);
    if (value.size() != 11) {
        return {false, "IFSC 11 character ka hona chahiye"};
    }
    for (std::size_t i = 0; i < 4; ++i) {
        if (!isUpperAlpha(value[i])) {
            return {false, "IFSC ke pehle 4 character letter hone chahiye"};
        }
    }
    if (value[4] != '0') {
        return {false, "IFSC ka 5th character '0' hona chahiye"};
    }
    for (std::size_t i = 5; i < 11; ++i) {
        if (!isUpperAlnum(value[i])) {
            return {false, "IFSC ke aakhri 6 character alphanumeric hone chahiye"};
        }
    }
    return {true, ""};
}

bool India::isValidIfsc(std::string_view ifsc)
{
    return checkIfsc(ifsc).ok;
}

// ---- Aadhaar ----

India::Validation India::checkAadhaar(std::string_view aadhaar)
{
    const std::string value = normalize(aadhaar);
    if (value.size() != 12) {
        return {false, "Aadhaar 12 digit ka hona chahiye"};
    }
    for (const char ch : value) {
        if (!isDigitChar(ch)) {
            return {false, "Aadhaar me sirf digit chahiye"};
        }
    }
    if (value[0] < '2') {
        return {false, "Aadhaar ka pehla digit 2-9 hona chahiye"};
    }
    if (verhoeffChecksum(value) != 0) {
        return {false, "Aadhaar ka Verhoeff checksum galat hai"};
    }
    return {true, ""};
}

bool India::isValidAadhaar(std::string_view aadhaar)
{
    return checkAadhaar(aadhaar).ok;
}

std::string India::maskAadhaar(std::string_view aadhaar)
{
    const std::string value = normalize(aadhaar);
    if (value.size() != 12) {
        return "";
    }
    return "XXXX XXXX " + value.substr(8, 4);
}

// ---- mobile ----

India::Validation India::checkMobile(std::string_view mobile)
{
    const std::string value = normalizeMobile(mobile);
    if (value.empty()) {
        return {false, "mobile 10 digit ka hona chahiye (6-9 se shuru)"};
    }
    return {true, ""};
}

bool India::isValidMobile(std::string_view mobile)
{
    return checkMobile(mobile).ok;
}

std::string India::normalizeMobile(std::string_view mobile)
{
    // sirf digit aur ek optional leading '+'
    std::string digits;
    std::size_t i = 0;
    while (i < mobile.size() && std::isspace(static_cast<unsigned char>(mobile[i])) != 0) {
        ++i;
    }
    bool hasPlus = false;
    if (i < mobile.size() && mobile[i] == '+') {
        hasPlus = true;
        ++i;
    }
    for (; i < mobile.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(mobile[i]);
        if (std::isspace(ch) != 0 || ch == '-' || ch == '(' || ch == ')' || ch == '.') {
            continue;
        }
        if (ch >= '0' && ch <= '9') {
            digits.push_back(static_cast<char>(ch));
            continue;
        }
        return "";   // koi aur character -> galat
    }
    if (digits.size() == 10) {
        if (hasPlus) {
            return "";   // "+9876543210" -> country code ke bina plus galat
        }
    } else if (digits.size() == 12) {
        if (digits.compare(0, 2, "91") != 0) {
            return "";
        }
        digits = digits.substr(2);
    } else if (digits.size() == 11) {
        if (digits[0] != '0') {
            return "";
        }
        digits = digits.substr(1);
    } else {
        return "";
    }
    if (digits.size() != 10) {
        return "";
    }
    if (digits[0] < '6' || digits[0] > '9') {
        return "";
    }
    return digits;
}

// ---- vehicle registration ----

India::Validation India::checkVehicle(std::string_view reg)
{
    const std::string value = normalize(reg);
    if (value.size() < 6) {
        return {false, "vehicle number bahut chhota hai"};
    }
    for (const char ch : value) {
        if (!isUpperAlnum(ch)) {
            return {false, "vehicle number me sirf A-Z aur 0-9 chahiye"};
        }
    }

    // BH series: 22BH1234AA (2 digit year + BH + 4 digit + 2 letter)
    if (value.size() == 10 && value[2] == 'B' && value[3] == 'H') {
        for (std::size_t i = 0; i < 2; ++i) {
            if (!isDigitChar(value[i])) {
                return {false, "BH series me pehle 2 character digit hone chahiye"};
            }
        }
        for (std::size_t i = 4; i < 8; ++i) {
            if (!isDigitChar(value[i])) {
                return {false, "BH series me 4 digit ka number hona chahiye"};
            }
        }
        for (std::size_t i = 8; i < 10; ++i) {
            if (!isUpperAlpha(value[i])) {
                return {false, "BH series me aakhir me 2 letter hone chahiye"};
            }
        }
        return {true, ""};
    }

    // normal: SS + district(1-2 digit) + series(0-3 letter) + number(1-4 digit)
    const std::string stateCode = value.substr(0, 2);
    if (lookupState(kVehicleStates, stateCode) == nullptr) {
        return {false, "vehicle ka state code '" + stateCode + "' galat hai"};
    }
    std::size_t i = 2;
    std::size_t districtDigits = 0;
    while (i < value.size() && isDigitChar(value[i]) && districtDigits < 2) {
        ++i;
        ++districtDigits;
    }
    if (districtDigits == 0) {
        return {false, "RTO district code (1-2 digit) missing hai"};
    }
    std::size_t seriesLetters = 0;
    while (i < value.size() && isUpperAlpha(value[i]) && seriesLetters < 3) {
        ++i;
        ++seriesLetters;
    }
    std::size_t numberDigits = 0;
    while (i < value.size() && isDigitChar(value[i]) && numberDigits < 4) {
        ++i;
        ++numberDigits;
    }
    if (i != value.size()) {
        return {false, "vehicle number ka format galat hai"};
    }
    if (numberDigits == 0) {
        return {false, "vehicle number me registration number (digit) missing hai"};
    }
    return {true, ""};
}

bool India::isValidVehicle(std::string_view reg)
{
    return checkVehicle(reg).ok;
}

std::string India::vehicleStateCode(std::string_view reg)
{
    const std::string value = normalize(reg);
    if (value.size() < 2) {
        return "";
    }
    const std::string code = value.substr(0, 2);
    return lookupState(kVehicleStates, code) == nullptr ? "" : code;
}

std::string India::vehicleStateName(std::string_view code)
{
    const std::string value = normalize(code);
    const char* name = lookupState(kVehicleStates, value);
    return name == nullptr ? "" : name;
}

// ---- UPI ----

India::Validation India::checkUpi(std::string_view upi)
{
    const std::string value = trimText(upi);
    const std::size_t at = value.find('@');
    if (at == std::string::npos) {
        return {false, "UPI id me '@' hona chahiye"};
    }
    if (value.find('@', at + 1) != std::string::npos) {
        return {false, "UPI id me ek hi '@' ho sakta hai"};
    }
    const std::string local = value.substr(0, at);
    const std::string handle = value.substr(at + 1);
    if (local.size() < 2 || local.size() > 80) {
        return {false, "UPI id ka naam 2-80 character ka hona chahiye"};
    }
    if (handle.size() < 2 || handle.size() > 64) {
        return {false, "UPI handle 2-64 character ka hona chahiye"};
    }
    for (const char ch : local) {
        const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        if (!isUpperAlnum(up) && ch != '.' && ch != '-' && ch != '_') {
            return {false, "UPI naam me galat character hai"};
        }
    }
    if (local.front() == '.' || local.back() == '.' || local.find("..") != std::string::npos) {
        return {false, "UPI naam me '.' galat jagah par hai"};
    }
    for (const char ch : handle) {
        const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        if (!isUpperAlnum(up) && ch != '.') {
            return {false, "UPI handle me galat character hai"};
        }
    }
    if (handle.front() == '.' || handle.back() == '.') {
        return {false, "UPI handle '.' se shuru/khatam nahi ho sakta"};
    }
    return {true, ""};
}

bool India::isValidUpi(std::string_view upi)
{
    return checkUpi(upi).ok;
}

std::string India::upiHandle(std::string_view upi)
{
    const std::string value = trimText(upi);
    const std::size_t at = value.find('@');
    if (at == std::string::npos) {
        return "";
    }
    return value.substr(at + 1);
}

} // namespace nova
