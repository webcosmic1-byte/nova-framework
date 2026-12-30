// ============================================================
//  nova::Game UI — implementation (immediate-mode widgets on Canvas)
// ============================================================

#include <nova/Game/Ui.hpp>

#include <nova/Game/Font.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace nova {

namespace {

// rect (float) ko pixels me — right/bottom se width nikalte hai taaki
// edge ek hi pixel par ruke (rounding se 1px ka gap na bane).
void fillRectF(Canvas& canvas, const UiRect& rect, Rgba color)
{
    if (rect.empty()) return;
    const int x0 = static_cast<int>(std::lround(rect.x));
    const int y0 = static_cast<int>(std::lround(rect.y));
    const int x1 = static_cast<int>(std::lround(rect.right()));
    const int y1 = static_cast<int>(std::lround(rect.bottom()));
    if (x1 <= x0 || y1 <= y0) return;
    canvas.fillRect(x0, y0, x1 - x0, y1 - y0, color);
}

float clamp01(float value)
{
    if (!(value > 0.0f)) return 0.0f;       // NaN bhi 0 ho jaata hai
    if (value > 1.0f) return 1.0f;
    return value;
}

} // namespace

// ============================================================
//  uiId — FNV-1a 64-bit hash (0 kabhi nahi, wo "koi id nahi" hai)
// ============================================================
UiId uiId(const std::string& name)
{
    std::uint64_t hash = 1469598103934665603ULL;
    for (char c : name) {
        hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(c));
        hash *= 1099511628211ULL;
    }
    if (hash == 0) hash = 1;
    return hash;
}

// ============================================================
//  UiTheme
// ============================================================
UiTheme UiTheme::dark()
{
    return UiTheme();     // defaults hi dark palette hai
}

UiTheme UiTheme::light()
{
    UiTheme theme;
    theme.panel = Rgba(236, 238, 244, 245);
    theme.panelBorder = Rgba(180, 184, 196, 255);
    theme.text = Rgba(24, 26, 34, 255);
    theme.textMuted = Rgba(110, 114, 128, 255);
    theme.button = Rgba(214, 218, 228, 255);
    theme.buttonHover = Rgba(228, 232, 242, 255);
    theme.buttonActive = Rgba(120, 170, 240, 255);
    theme.buttonDisabled = Rgba(226, 226, 230, 255);
    theme.buttonText = Rgba(20, 22, 30, 255);
    theme.accent = Rgba(40, 110, 220, 255);
    theme.track = Rgba(206, 210, 222, 255);
    theme.focus = Rgba(230, 140, 20, 255);
    theme.field = Rgba(252, 252, 255, 255);
    theme.fieldBorder = Rgba(150, 154, 168, 255);
    theme.caret = Rgba(24, 26, 34, 255);
    return theme;
}

// ============================================================
//  frame
// ============================================================
void UiContext::beginFrame(Input& input, Canvas& canvas, float dt)
{
    input_ = &input;
    canvas_ = &canvas;
    dt_ = dt > 0.0f ? dt : 0.0f;
    time_ += dt_;
    ++frameCount_;
    inFrame_ = true;
    hotId_ = kNoUiId;      // hot har frame dobara tay hota hai
}

void UiContext::endFrame()
{
    // agar active widget ke saath mouse hi chhod diya gaya (widget gayab ho gaya)
    // to active state bhi saaf kar do
    if (input_ != nullptr && activeId_ != kNoUiId &&
        !input_->mouseButtonDown(MouseButton::Left)) {
        activeId_ = kNoUiId;
    }
    inFrame_ = false;
    input_ = nullptr;
    canvas_ = nullptr;
}

void UiContext::clearState()
{
    hotId_ = kNoUiId;
    activeId_ = kNoUiId;
    focusId_ = kNoUiId;
}

// ============================================================
//  mouse helpers
// ============================================================
bool UiContext::mouseInside(const UiRect& rect) const
{
    if (!inFrame_ || input_ == nullptr) return false;
    return rect.contains(input_->mousePosition());
}

bool UiContext::mouseOver(const UiRect& rect) const
{
    return inFrame_ && mouseInside(rect);
}

bool UiContext::mouseClicked(const UiRect& rect) const
{
    return inFrame_ && input_ != nullptr && mouseInside(rect) &&
           input_->mouseButtonPressed(MouseButton::Left);
}

// ============================================================
//  drawing helpers
// ============================================================
void UiContext::drawText(const UiRect& rect, const std::string& text, Rgba color,
                         UiAlign align) const
{
    if (canvas_ == nullptr || text.empty()) return;

    const BitmapFont& font = BitmapFont::standard();
    const int lineHeight = font.lineSpacing();
    const int y = static_cast<int>(
        std::lround(rect.y + (rect.h - static_cast<float>(lineHeight)) * 0.5f));

    int x = static_cast<int>(std::lround(rect.x));
    BitmapFont::Align fontAlign = BitmapFont::Align::Left;
    if (align == UiAlign::Center) {
        fontAlign = BitmapFont::Align::Center;
        x = static_cast<int>(std::lround(rect.center().x));
    } else if (align == UiAlign::Right) {
        fontAlign = BitmapFont::Align::Right;
        x = static_cast<int>(std::lround(rect.right()));
    }
    font.drawText(*canvas_, text, x, y, color, fontAlign);
}

void UiContext::drawBorder(const UiRect& rect, Rgba color) const
{
    if (canvas_ == nullptr) return;
    fillRectF(*canvas_, UiRect(rect.x, rect.y, rect.w, 1.0f), color);
    fillRectF(*canvas_, UiRect(rect.x, rect.bottom() - 1.0f, rect.w, 1.0f), color);
    fillRectF(*canvas_, UiRect(rect.x, rect.y, 1.0f, rect.h), color);
    fillRectF(*canvas_, UiRect(rect.right() - 1.0f, rect.y, 1.0f, rect.h), color);
}

void UiContext::drawFocusRing(const UiRect& rect) const
{
    drawBorder(UiRect(rect.x - 1.0f, rect.y - 1.0f, rect.w + 2.0f, rect.h + 2.0f), theme_.focus);
}

// ============================================================
//  label
// ============================================================
void UiContext::label(const UiRect& rect, const std::string& text, UiAlign align)
{
    label(rect, text, theme_.text, align);
}

void UiContext::label(const UiRect& rect, const std::string& text, Rgba color, UiAlign align)
{
    if (!inFrame_ || canvas_ == nullptr) return;
    drawText(rect, text, color, align);
}

// ============================================================
//  panel
// ============================================================
void UiContext::panel(const UiRect& rect)
{
    panel(rect, theme_.panel, theme_.panelBorder);
}

void UiContext::panel(const UiRect& rect, Rgba background, Rgba border)
{
    if (!inFrame_ || canvas_ == nullptr || rect.empty()) return;
    fillRectF(*canvas_, rect, background);
    drawBorder(rect, border);
}

// ============================================================
//  button
// ============================================================
bool UiContext::button(const std::string& idName, const UiRect& rect, const std::string& text,
                       bool enabled)
{
    const UiId id = uiId(idName);
    if (!inFrame_ || canvas_ == nullptr || input_ == nullptr || rect.empty()) return false;

    const bool over = enabled && mouseInside(rect);
    if (over) hotId_ = id;

    // press par active, release par click (agar release bhi rect ke andar hua)
    if (over && input_->mouseButtonPressed(MouseButton::Left)) {
        activeId_ = id;
        focusId_ = id;
    }

    const bool held = (activeId_ == id);
    bool clicked = false;
    if (held && input_->mouseButtonReleased(MouseButton::Left)) {
        clicked = over;
        activeId_ = kNoUiId;
    } else if (held && !input_->mouseButtonDown(MouseButton::Left)) {
        activeId_ = kNoUiId;       // mouse kahin aur jaake chhoot gaya
    }

    // ---- draw ----
    Rgba background = enabled ? theme_.button : theme_.buttonDisabled;
    if (enabled && over) background = held ? theme_.buttonActive : theme_.buttonHover;

    fillRectF(*canvas_, rect, background);
    drawBorder(rect, theme_.panelBorder);
    drawText(rect.inset(2.0f, 0.0f), text,
             enabled ? theme_.buttonText : theme_.textMuted, UiAlign::Center);
    if (focusId_ == id) drawFocusRing(rect);

    return clicked;
}

// ============================================================
//  checkbox
// ============================================================
bool UiContext::checkbox(const std::string& idName, const UiRect& rect, const std::string& text,
                         bool& value)
{
    const UiId id = uiId(idName);
    if (!inFrame_ || canvas_ == nullptr || input_ == nullptr || rect.empty()) return false;

    const float boxSize = std::min(16.0f, rect.h);
    const UiRect box(rect.x, rect.y + (rect.h - boxSize) * 0.5f, boxSize, boxSize);

    const bool over = mouseInside(rect);
    if (over) hotId_ = id;

    if (over && input_->mouseButtonPressed(MouseButton::Left)) {
        activeId_ = id;
        focusId_ = id;
    }

    bool changed = false;
    const bool held = (activeId_ == id);
    if (held && input_->mouseButtonReleased(MouseButton::Left)) {
        if (over) {
            value = !value;
            changed = true;
        }
        activeId_ = kNoUiId;
    } else if (held && !input_->mouseButtonDown(MouseButton::Left)) {
        activeId_ = kNoUiId;
    }

    // ---- draw ----
    fillRectF(*canvas_, box, theme_.field);
    drawBorder(box, (over || held) ? theme_.accent : theme_.fieldBorder);
    if (value) {
        const UiRect tick = box.inset(3.0f);
        if (!tick.empty()) fillRectF(*canvas_, tick, theme_.accent);
    }
    const UiRect textRect(box.right() + 4.0f, rect.y, rect.w - boxSize - 4.0f, rect.h);
    drawText(textRect, text, theme_.text, UiAlign::Left);
    if (focusId_ == id) drawFocusRing(box);

    return changed;
}

// ============================================================
//  slider
// ============================================================
bool UiContext::slider(const std::string& idName, const UiRect& rect, float& value, float minValue,
                       float maxValue)
{
    const UiId id = uiId(idName);
    if (!inFrame_ || canvas_ == nullptr || input_ == nullptr || rect.empty()) return false;
    if (!(maxValue > minValue)) return false;

    const bool over = mouseInside(rect);
    if (over) hotId_ = id;

    // value ko shuru me hi range me laao; bahar se aayi value bhi change maani jaye
    // (pehle changed clamp se pehle nikalta tha, isliye caller ko pata hi nahi chalta tha)
    const float incoming = value;
    if (value < minValue) { value = minValue; }
    if (value > maxValue) { value = maxValue; }
    bool changed = (value != incoming);

    if (over && input_->mouseButtonPressed(MouseButton::Left)) {
        activeId_ = id;
        focusId_ = id;
    }

    const bool held = (activeId_ == id);
    if (held && input_->mouseButtonDown(MouseButton::Left)) {
        // mouse ka x -> 0..1 -> minValue..maxValue (click karte hi wahan jump)
        const float t = clamp01((input_->mousePosition().x - rect.x) / rect.w);
        const float next = minValue + t * (maxValue - minValue);
        if (next != value) {
            value = next;
            changed = true;
        }
    }
    if (held && !input_->mouseButtonDown(MouseButton::Left)) activeId_ = kNoUiId;

    // value ko hamesha range me rakho (drag ke baad bhi)
    if (value < minValue) { value = minValue; }
    if (value > maxValue) { value = maxValue; }
    const float ratio = clamp01((value - minValue) / (maxValue - minValue));

    // ---- draw ----
    fillRectF(*canvas_, rect, theme_.track);
    drawBorder(rect, theme_.fieldBorder);
    const float fillWidth = rect.w * ratio;
    if (fillWidth > 0.0f) fillRectF(*canvas_, UiRect(rect.x, rect.y, fillWidth, rect.h), theme_.accent);

    const float thumbWidth = std::min(6.0f, rect.w);
    float thumbX = rect.x + fillWidth - thumbWidth * 0.5f;
    thumbX = std::max(rect.x, std::min(thumbX, rect.right() - thumbWidth));
    fillRectF(*canvas_, UiRect(thumbX, rect.y - 1.0f, thumbWidth, rect.h + 2.0f), theme_.text);
    if (focusId_ == id) drawFocusRing(rect);

    return changed;
}

// ============================================================
//  textField
// ============================================================
bool UiContext::textField(const std::string& idName, const UiRect& rect, std::string& text)
{
    const UiId id = uiId(idName);
    if (!inFrame_ || canvas_ == nullptr || input_ == nullptr || rect.empty()) return false;

    const bool over = mouseInside(rect);
    if (over) hotId_ = id;

    if (over && input_->mouseButtonPressed(MouseButton::Left)) {
        focusId_ = id;
    } else if (!over && input_->mouseButtonPressed(MouseButton::Left) && focusId_ == id) {
        focusId_ = kNoUiId;        // bahar click -> focus chala gaya
    }

    bool changed = false;
    const bool focused = (focusId_ == id);
    if (focused) {
        for (char c : input_->text()) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (c == '\b') {
                // backspace do jagah se aata hai (text stream + key state) — jab
                // key already pressed hai to text stream wala chhod do, warna
                // ek press par do akshar delete ho jaate the
                if (!input_->keyPressed(Key::Backspace) && !text.empty()) {
                    text.pop_back();
                    changed = true;
                }
            } else if (uc >= 32 && uc != 127) {
                // control characters chhod kar sab kuch (UTF-8 / Devanagari bhi)
                text.push_back(c);
                changed = true;
            }
        }
        if (input_->keyPressed(Key::Backspace) && !text.empty()) {
            text.pop_back();
            changed = true;
        }
        if (input_->keyPressed(Key::Enter) || input_->keyPressed(Key::Escape)) {
            focusId_ = kNoUiId;
        }
    }

    // ---- draw ----
    fillRectF(*canvas_, rect, theme_.field);
    drawBorder(rect, focused ? theme_.accent : theme_.fieldBorder);

    const BitmapFont& font = BitmapFont::standard();
    const UiRect inner = rect.inset(3.0f, 0.0f);
    drawText(inner, text, theme_.text, UiAlign::Left);

    if (focused) {
        // caret — text ke turant baad ek 1px dhaari (blink: aadhe second on)
        const int caretX = static_cast<int>(std::lround(inner.x)) +
                           font.measureWidth(text);
        const int lineHeight = font.lineSpacing();
        const int caretY = static_cast<int>(
            std::lround(rect.y + (rect.h - static_cast<float>(lineHeight)) * 0.5f));
        const bool blinkOn = std::fmod(time_, 1.0f) < 0.5f;
        if (blinkOn) {
            fillRectF(*canvas_, UiRect(static_cast<float>(caretX), static_cast<float>(caretY), 1.0f,
                                       static_cast<float>(lineHeight)),
                      theme_.caret);
        }
    }

    return changed;
}

// ============================================================
//  progressBar / health bar
// ============================================================
float UiContext::progressBar(const UiRect& rect, float value, float maxValue)
{
    return progressBar(rect, value, maxValue, theme_.accent);
}

float UiContext::progressBar(const UiRect& rect, float value, float maxValue, Rgba fillColor)
{
    if (!inFrame_ || canvas_ == nullptr) return 0.0f;

    float ratio = 0.0f;
    if (maxValue > 0.0f) ratio = clamp01(value / maxValue);

    if (!rect.empty()) {
        fillRectF(*canvas_, rect, theme_.track);
        drawBorder(rect, theme_.fieldBorder);
        const float fillWidth = rect.w * ratio;
        if (fillWidth > 0.0f) {
            fillRectF(*canvas_, UiRect(rect.x, rect.y, fillWidth, rect.h), fillColor);
        }
    }
    return ratio;
}

// ============================================================
//  menu — vertical list of buttons
// ============================================================
int UiContext::menu(const std::string& idName, const UiRect& area,
                    const std::vector<std::string>& items, int selected, float itemHeight)
{
    if (!inFrame_ || canvas_ == nullptr || items.empty() || itemHeight <= 0.0f) return -1;

    int clicked = -1;
    float y = area.y;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const UiRect item(area.x, y, area.w, itemHeight);
        const std::string itemId = idName + "#" + std::to_string(i);
        if (button(itemId, item, items[i], true)) clicked = static_cast<int>(i);

        if (static_cast<int>(i) == selected) {
            fillRectF(*canvas_, UiRect(area.x, y, 3.0f, itemHeight), theme_.accent);
        }
        y += itemHeight;
    }
    return clicked;
}

} // namespace nova
