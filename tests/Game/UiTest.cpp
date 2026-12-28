// ============================================================
//  nova::Game UI self-check — immediate-mode widgets on a Canvas
//  (koi window nahi: Canvas + Input haath me bana ke check karte hain)
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <string>
#include <vector>

using namespace nova;

namespace {

int countOpaque(const Canvas& canvas)
{
    int count = 0;
    for (int y = 0; y < canvas.height(); ++y) {
        for (int x = 0; x < canvas.width(); ++x) {
            if (canvas.pixel(x, y).a != 0) ++count;
        }
    }
    return count;
}

int countOpaqueIn(const Canvas& canvas, int x0, int y0, int x1, int y1)
{
    int count = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (canvas.pixel(x, y).a != 0) ++count;
        }
    }
    return count;
}

// ek chhota frame harness — jaise asli game loop me hota hai
struct Harness {
    UiContext ui;
    Canvas canvas;
    Input input;

    Harness(int width, int height) : canvas(width, height) {}

    void begin(float dt = 1.0f / 60.0f) { ui.beginFrame(input, canvas, dt); }
    void end()
    {
        ui.endFrame();
        input.beginFrame();     // agle frame ke liye pressed / released / text clear
    }

    void moveTo(float x, float y) { input.setMousePosition(x, y); }
    void press() { input.setMouseButton(MouseButton::Left, true); }
    void release() { input.setMouseButton(MouseButton::Left, false); }
};

} // namespace

NOVA_TEST_MAIN("ui")

    // ============================================================
    //  uiId — naam ka hash
    // ============================================================
    {
        const UiId play = uiId("play");
        NOVA_CHECK_EQ(play, uiId("play"));            // wahi naam = wahi id
        NOVA_CHECK_NE(play, uiId("quit"));
        NOVA_CHECK_NE(play, kNoUiId);
        NOVA_CHECK_NE(uiId(""), kNoUiId);             // khaali naam bhi ek id hai
        NOVA_CHECK_NE(uiId("menu#0"), uiId("menu#1"));
    }

    // ============================================================
    //  UiRect
    // ============================================================
    {
        const UiRect empty;
        NOVA_CHECK_TRUE(empty.empty());
        NOVA_CHECK_FALSE(empty.contains(0.0f, 0.0f));

        const UiRect rect(10.0f, 20.0f, 100.0f, 40.0f);
        NOVA_CHECK_FALSE(rect.empty());
        NOVA_CHECK_NEAR(rect.right(), 110.0f, 1e-4f);
        NOVA_CHECK_NEAR(rect.bottom(), 60.0f, 1e-4f);
        NOVA_CHECK_NEAR(rect.center().x, 60.0f, 1e-4f);
        NOVA_CHECK_NEAR(rect.center().y, 40.0f, 1e-4f);

        NOVA_CHECK_TRUE(rect.contains(10.0f, 20.0f));      // top-left andar
        NOVA_CHECK_TRUE(rect.contains(109.9f, 59.9f));
        NOVA_CHECK_FALSE(rect.contains(110.0f, 59.0f));    // right edge bahar
        NOVA_CHECK_FALSE(rect.contains(50.0f, 60.0f));     // bottom edge bahar
        NOVA_CHECK_FALSE(rect.contains(9.0f, 20.0f));
        NOVA_CHECK_TRUE(rect.contains(Vec2(50.0f, 30.0f)));

        const UiRect inner = rect.inset(2.0f);
        NOVA_CHECK_NEAR(inner.x, 12.0f, 1e-4f);
        NOVA_CHECK_NEAR(inner.w, 96.0f, 1e-4f);
        NOVA_CHECK_TRUE(rect == UiRect(10.0f, 20.0f, 100.0f, 40.0f));
        NOVA_CHECK_TRUE(rect != inner);

        NOVA_CHECK_TRUE(UiRect(0.0f, 0.0f, 0.0f, 10.0f).empty());
        NOVA_CHECK_TRUE(UiRect(0.0f, 0.0f, 10.0f, -1.0f).empty());
    }

    // ============================================================
    //  UiTheme
    // ============================================================
    {
        const UiTheme dark = UiTheme::dark();
        const UiTheme light = UiTheme::light();
        NOVA_CHECK_TRUE(dark.panel != light.panel);
        NOVA_CHECK_TRUE(dark.text != light.text);
        NOVA_CHECK_TRUE(dark.button != dark.buttonHover);      // hover alag dikhe
        NOVA_CHECK_TRUE(dark.button != dark.buttonActive);
        NOVA_CHECK_TRUE(dark.accent != dark.track);
        NOVA_CHECK_TRUE(dark.buttonDisabled != dark.button);
        NOVA_CHECK_TRUE(UiTheme::dark().panel == dark.panel);   // har baar wahi
        NOVA_CHECK_EQ(dark.panel.a, 235);
    }

    // ============================================================
    //  frame — beginFrame / endFrame / time / frameCount
    // ============================================================
    {
        UiContext ui;
        Canvas canvas(64, 32);
        Input input;

        NOVA_CHECK_FALSE(ui.inFrame());
        NOVA_CHECK_FALSE(ui.hasCanvas());
        NOVA_CHECK_EQ(ui.frameCount(), 0);

        ui.beginFrame(input, canvas, 0.5f);
        NOVA_CHECK_TRUE(ui.inFrame());
        NOVA_CHECK_TRUE(ui.hasCanvas());
        NOVA_CHECK_EQ(ui.frameCount(), 1);
        NOVA_CHECK_NEAR(ui.time(), 0.5f, 1e-5f);
        NOVA_CHECK_NEAR(ui.deltaTime(), 0.5f, 1e-5f);
        NOVA_CHECK_EQ(ui.hotId(), kNoUiId);

        ui.endFrame();
        NOVA_CHECK_FALSE(ui.inFrame());
        NOVA_CHECK_FALSE(ui.hasCanvas());

        ui.beginFrame(input, canvas, 0.25f);
        NOVA_CHECK_EQ(ui.frameCount(), 2);
        NOVA_CHECK_NEAR(ui.time(), 0.75f, 1e-5f);
        ui.endFrame();

        // negative dt -> 0 (time peeche nahi jaata)
        ui.beginFrame(input, canvas, -5.0f);
        NOVA_CHECK_NEAR(ui.time(), 0.75f, 1e-5f);
        ui.endFrame();

        // default dt = 1/60
        ui.beginFrame(input, canvas);
        NOVA_CHECK_NEAR(ui.time(), 0.75 + 1.0 / 60.0, 1e-4f);
        ui.endFrame();
    }

    // ============================================================
    //  frame ke bahar widget -> kuch draw nahi, koi crash nahi
    // ============================================================
    {
        UiContext ui;
        const UiRect rect(0.0f, 0.0f, 40.0f, 20.0f);
        bool value = false;
        float sliderValue = 0.5f;
        std::string text = "abc";

        NOVA_CHECK_FALSE(ui.button("b", rect, "Play"));
        NOVA_CHECK_FALSE(ui.checkbox("c", rect, "Sound", value));
        NOVA_CHECK_FALSE(ui.slider("s", rect, sliderValue, 0.0f, 1.0f));
        NOVA_CHECK_FALSE(ui.textField("t", rect, text));
        NOVA_CHECK_NEAR(ui.progressBar(rect, 5.0f, 10.0f), 0.0f, 1e-6f);
        NOVA_CHECK_EQ(ui.menu("m", rect, {"A", "B"}, 0, 20.0f), -1);
        NOVA_CHECK_FALSE(ui.mouseOver(rect));
        NOVA_CHECK_FALSE(ui.mouseClicked(rect));
        ui.label(rect, "x");           // chup-chaap ignore
        ui.panel(rect);

        NOVA_CHECK_FALSE(value);
        NOVA_CHECK_STR_EQ(text, "abc");
        NOVA_CHECK_NEAR(sliderValue, 0.5f, 1e-6f);
    }

    // ============================================================
    //  label — canvas par pixels bante hain, align kaam karta hai
    // ============================================================
    {
        Harness h(80, 16);
        h.begin();
        NOVA_CHECK_EQ(countOpaque(h.canvas), 0);
        h.ui.label(UiRect(0.0f, 0.0f, 80.0f, 16.0f), "Hi");
        NOVA_CHECK_GT(countOpaque(h.canvas), 0);
        NOVA_CHECK_GT(countOpaqueIn(h.canvas, 0, 0, 16, 16), 0);   // left se shuru
        h.end();

        // Center align: text beech me, shuruaat khaali
        Harness hc(80, 16);
        hc.begin();
        hc.ui.label(UiRect(0.0f, 0.0f, 80.0f, 16.0f), "Hi", UiAlign::Center);
        NOVA_CHECK_EQ(countOpaqueIn(hc.canvas, 0, 0, 30, 16), 0);
        NOVA_CHECK_GT(countOpaqueIn(hc.canvas, 31, 0, 49, 16), 0);
        NOVA_CHECK_EQ(countOpaqueIn(hc.canvas, 50, 0, 80, 16), 0);
        hc.end();

        // Right align: aakhir me
        Harness hr(80, 16);
        hr.begin();
        hr.ui.label(UiRect(0.0f, 0.0f, 80.0f, 16.0f), "Hi", UiAlign::Right);
        NOVA_CHECK_GT(countOpaqueIn(hr.canvas, 62, 0, 80, 16), 0);
        NOVA_CHECK_EQ(countOpaqueIn(hr.canvas, 0, 0, 60, 16), 0);
        hr.end();

        // apna rang
        Harness hcol(80, 16);
        hcol.begin();
        const Rgba custom(255, 0, 0, 255);
        hcol.ui.label(UiRect(0.0f, 0.0f, 80.0f, 16.0f), "Hi", custom);
        int red = 0;
        for (int y = 0; y < hcol.canvas.height(); ++y) {
            for (int x = 0; x < hcol.canvas.width(); ++x) {
                if (hcol.canvas.pixel(x, y) == custom) ++red;
            }
        }
        NOVA_CHECK_GT(red, 0);
        hcol.end();
    }

    // ============================================================
    //  panel — background + 1px border, bahar kuch nahi
    // ============================================================
    {
        Harness h(100, 80);
        h.begin();
        h.ui.panel(UiRect(10.0f, 10.0f, 40.0f, 30.0f));
        NOVA_CHECK_TRUE(h.canvas.pixel(15, 15) == h.ui.theme().panel);
        NOVA_CHECK_TRUE(h.canvas.pixel(10, 10) == h.ui.theme().panelBorder);
        NOVA_CHECK_TRUE(h.canvas.pixel(49, 39) == h.ui.theme().panelBorder);
        NOVA_CHECK_EQ(h.canvas.pixel(9, 9).a, 0);            // panel ke bahar
        NOVA_CHECK_EQ(h.canvas.pixel(50, 40).a, 0);
        h.end();

        // apne rang ke saath
        Harness h2(60, 40);
        h2.begin();
        const Rgba bg(1, 2, 3, 255);
        const Rgba border(200, 100, 50, 255);
        h2.ui.panel(UiRect(5.0f, 5.0f, 20.0f, 20.0f), bg, border);
        NOVA_CHECK_TRUE(h2.canvas.pixel(12, 12) == bg);
        NOVA_CHECK_TRUE(h2.canvas.pixel(5, 12) == border);
        h2.end();
    }

    // ============================================================
    //  button — hover / press / release ka poora cycle
    // ============================================================
    {
        Harness h(200, 120);
        const UiRect rect(20.0f, 20.0f, 100.0f, 24.0f);
        const UiId playId = uiId("play");

        // 1) mouse bahar — na hot, na click
        h.moveTo(5.0f, 5.0f);
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", rect, "Play"));
        NOVA_CHECK_EQ(h.ui.hotId(), kNoUiId);
        NOVA_CHECK_FALSE(h.ui.mouseOver(rect));
        NOVA_CHECK_TRUE(h.canvas.pixel(30, 30) == h.ui.theme().button);
        h.end();

        // 2) mouse upar — hot, hover rang, par click nahi
        h.moveTo(30.0f, 30.0f);
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", rect, "Play"));
        NOVA_CHECK_EQ(h.ui.hotId(), playId);
        NOVA_CHECK_TRUE(h.ui.isHot(playId));
        NOVA_CHECK_FALSE(h.ui.isActive(playId));
        NOVA_CHECK_TRUE(h.ui.mouseOver(rect));
        NOVA_CHECK_TRUE(h.ui.mouseClicked(rect) == false);        // abhi kuch nahi dabaya
        NOVA_CHECK_TRUE(h.canvas.pixel(30, 30) == h.ui.theme().buttonHover);
        h.end();

        // 3) dabaya — active, abhi click nahi
        h.press();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", rect, "Play"));
        NOVA_CHECK_TRUE(h.ui.isActive(playId));
        NOVA_CHECK_TRUE(h.ui.isFocused(playId));                  // press par focus bhi
        NOVA_CHECK_TRUE(h.ui.mouseClicked(rect));
        NOVA_CHECK_TRUE(h.canvas.pixel(30, 30) == h.ui.theme().buttonActive);
        NOVA_CHECK_TRUE(h.canvas.pixel(19, 19) == h.ui.theme().focus);   // focus ring
        h.end();

        // 4) chhoda (rect ke andar) — ab click
        h.release();
        h.begin();
        NOVA_CHECK_TRUE(h.ui.button("play", rect, "Play"));
        NOVA_CHECK_FALSE(h.ui.isActive(playId));
        h.end();

        // 5) agle frame me dobara click nahi
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", rect, "Play"));
        h.end();

        // 6) dabaya andar, chhoda bahar — click nahi
        h.moveTo(30.0f, 30.0f);
        h.press();
        h.begin();
        h.ui.button("play", rect, "Play");
        h.end();
        h.moveTo(190.0f, 110.0f);
        h.release();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", rect, "Play"));
        NOVA_CHECK_FALSE(h.ui.isActive(playId));
        h.end();

        // 7) enabled = false — click nahi, hot bhi nahi, rang disabled
        h.moveTo(30.0f, 30.0f);
        h.press();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", rect, "Play", false));
        NOVA_CHECK_EQ(h.ui.hotId(), kNoUiId);
        NOVA_CHECK_TRUE(h.canvas.pixel(30, 30) == h.ui.theme().buttonDisabled);
        h.end();
        h.release();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", rect, "Play", false));
        h.end();

        // 8) khaali rect -> kuch nahi
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("play", UiRect(0.0f, 0.0f, 0.0f, 0.0f), "Play"));
        h.end();
    }

    // ============================================================
    //  button — do alag buttons ka hot alag hota hai
    // ============================================================
    {
        Harness h(200, 80);
        const UiRect a(10.0f, 10.0f, 60.0f, 20.0f);
        const UiRect b(10.0f, 40.0f, 60.0f, 20.0f);

        h.moveTo(20.0f, 45.0f);          // b ke upar
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("a", a, "A"));
        NOVA_CHECK_FALSE(h.ui.button("b", b, "B"));
        NOVA_CHECK_EQ(h.ui.hotId(), uiId("b"));
        h.end();

        h.press();
        h.begin();
        h.ui.button("a", a, "A");
        h.ui.button("b", b, "B");
        NOVA_CHECK_TRUE(h.ui.isActive(uiId("b")));
        NOVA_CHECK_FALSE(h.ui.isActive(uiId("a")));
        h.end();

        h.release();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.button("a", a, "A"));
        NOVA_CHECK_TRUE(h.ui.button("b", b, "B"));
        h.end();
    }

    // ============================================================
    //  theme badalna — button ka rang badal jaata hai
    // ============================================================
    {
        Harness h(120, 60);
        const UiRect rect(10.0f, 10.0f, 80.0f, 20.0f);
        h.ui.setTheme(UiTheme::light());
        h.moveTo(5.0f, 5.0f);
        h.begin();
        h.ui.button("x", rect, "X");
        NOVA_CHECK_TRUE(h.canvas.pixel(15, 20) == h.ui.theme().button);
        NOVA_CHECK_TRUE(h.ui.theme().button == UiTheme::light().button);
        h.end();

        h.ui.theme().accent = Rgba(255, 0, 255, 255);      // theme ka field seedha badlo
        NOVA_CHECK_TRUE(h.ui.theme().accent == Rgba(255, 0, 255, 255));
    }

    // ============================================================
    //  checkbox
    // ============================================================
    {
        Harness h(160, 40);
        const UiRect rect(10.0f, 10.0f, 120.0f, 16.0f);
        bool sound = false;

        // click se toggle
        h.moveTo(20.0f, 18.0f);
        h.press();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.checkbox("sound", rect, "Sound", sound));
        NOVA_CHECK_FALSE(sound);
        NOVA_CHECK_TRUE(h.ui.isActive(uiId("sound")));
        NOVA_CHECK_TRUE(h.canvas.pixel(18, 18) == h.ui.theme().field);    // abhi tick nahi
        h.end();

        h.release();
        h.begin();
        NOVA_CHECK_TRUE(h.ui.checkbox("sound", rect, "Sound", sound));
        NOVA_CHECK_TRUE(sound);
        NOVA_CHECK_TRUE(h.canvas.pixel(18, 18) == h.ui.theme().accent);   // ab tick hai
        h.end();

        // dobara click -> wapas false
        h.press();
        h.begin();
        h.ui.checkbox("sound", rect, "Sound", sound);
        h.end();
        h.release();
        h.begin();
        NOVA_CHECK_TRUE(h.ui.checkbox("sound", rect, "Sound", sound));
        NOVA_CHECK_FALSE(sound);
        h.end();

        // bahar click -> kuch nahi badalta
        h.moveTo(2.0f, 2.0f);
        h.press();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.checkbox("sound", rect, "Sound", sound));
        h.end();
        h.release();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.checkbox("sound", rect, "Sound", sound));
        NOVA_CHECK_FALSE(sound);
        h.end();
    }

    // ============================================================
    //  slider — click se jump, drag se value, clamp
    // ============================================================
    {
        Harness h(200, 60);
        const UiRect rect(10.0f, 10.0f, 100.0f, 16.0f);
        float value = 0.0f;

        // hover + click beech me -> 5
        h.moveTo(60.0f, 18.0f);
        h.begin();
        NOVA_CHECK_FALSE(h.ui.slider("vol", rect, value, 0.0f, 10.0f));   // bina click kuch nahi
        NOVA_CHECK_NEAR(value, 0.0f, 1e-6f);
        h.end();

        h.press();
        h.begin();
        NOVA_CHECK_TRUE(h.ui.slider("vol", rect, value, 0.0f, 10.0f));
        NOVA_CHECK_NEAR(value, 5.0f, 1e-3f);
        NOVA_CHECK_TRUE(h.ui.isActive(uiId("vol")));
        h.end();

        // drag right edge tak -> 10
        h.moveTo(110.0f, 18.0f);
        h.begin();
        NOVA_CHECK_TRUE(h.ui.slider("vol", rect, value, 0.0f, 10.0f));
        NOVA_CHECK_NEAR(value, 10.0f, 1e-3f);
        h.end();

        // drag bahar -> clamp (10 hi rehta hai)
        h.moveTo(300.0f, 18.0f);
        h.begin();
        NOVA_CHECK_FALSE(h.ui.slider("vol", rect, value, 0.0f, 10.0f));   // value wahi hai
        NOVA_CHECK_NEAR(value, 10.0f, 1e-3f);
        h.end();

        // drag left se bahar -> 0
        h.moveTo(-50.0f, 18.0f);
        h.begin();
        NOVA_CHECK_TRUE(h.ui.slider("vol", rect, value, 0.0f, 10.0f));
        NOVA_CHECK_NEAR(value, 0.0f, 1e-3f);
        h.end();

        // chhoda -> active khatam, value nahi badalti
        h.moveTo(60.0f, 18.0f);
        h.release();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.slider("vol", rect, value, 0.0f, 10.0f));
        NOVA_CHECK_FALSE(h.ui.isActive(uiId("vol")));
        NOVA_CHECK_NEAR(value, 0.0f, 1e-6f);
        h.end();

        // mouse hilne se bina click ke value nahi badalti
        h.moveTo(85.0f, 18.0f);
        h.begin();
        NOVA_CHECK_FALSE(h.ui.slider("vol", rect, value, 0.0f, 10.0f));
        NOVA_CHECK_NEAR(value, 0.0f, 1e-6f);
        h.end();

        // galat range -> false, value waisi hi
        h.begin();
        NOVA_CHECK_FALSE(h.ui.slider("bad", rect, value, 5.0f, 5.0f));
        NOVA_CHECK_FALSE(h.ui.slider("bad", rect, value, 5.0f, 1.0f));
        NOVA_CHECK_NEAR(value, 0.0f, 1e-6f);
        h.end();

        // bahar se aayi value clamp ho jaati hai
        float wild = 99.0f;
        h.begin();
        h.ui.slider("wild", rect, wild, 0.0f, 10.0f);
        NOVA_CHECK_NEAR(wild, 10.0f, 1e-6f);
        h.end();

        // draw: fill accent hai, baaki track
        Harness hd(200, 60);
        float half = 5.0f;
        hd.begin();
        hd.ui.slider("vol", rect, half, 0.0f, 10.0f);
        NOVA_CHECK_TRUE(hd.canvas.pixel(30, 18) == hd.ui.theme().accent);   // aadha bhara
        NOVA_CHECK_TRUE(hd.canvas.pixel(100, 18) == hd.ui.theme().track);   // aage khaali
        hd.end();
    }

    // ============================================================
    //  textField — focus, typing, backspace, enter, bahar click
    // ============================================================
    {
        Harness h(200, 60);
        const UiRect rect(10.0f, 10.0f, 160.0f, 16.0f);
        std::string text;
        const UiId fieldId = uiId("name");

        // click se focus
        h.moveTo(20.0f, 18.0f);
        h.press();
        h.begin();
        NOVA_CHECK_FALSE(h.ui.textField("name", rect, text));
        NOVA_CHECK_TRUE(h.ui.isFocused(fieldId));
        NOVA_CHECK_EQ(h.ui.focusId(), fieldId);
        h.end();
        h.release();
        h.begin();
        h.ui.textField("name", rect, text);
        NOVA_CHECK_TRUE(h.ui.isFocused(fieldId));
        h.end();

        // type karna
        h.input.addText("nova");
        h.begin();
        NOVA_CHECK_TRUE(h.ui.textField("name", rect, text));
        NOVA_CHECK_STR_EQ(text, "nova");
        h.end();

        // jo char printable nahi hai wo ignore
        h.input.addText("A\x01" "B");
        h.begin();
        NOVA_CHECK_TRUE(h.ui.textField("name", rect, text));
        NOVA_CHECK_STR_EQ(text, "novaAB");
        h.end();

        // khaali text se kuch nahi badalta
        h.begin();
        NOVA_CHECK_FALSE(h.ui.textField("name", rect, text));
        NOVA_CHECK_STR_EQ(text, "novaAB");
        h.end();

        // backspace
        h.input.pressKey(Key::Backspace);
        h.begin();
        NOVA_CHECK_TRUE(h.ui.textField("name", rect, text));
        NOVA_CHECK_STR_EQ(text, "novaA");
        h.end();
        h.input.releaseKey(Key::Backspace);
        h.begin();
        NOVA_CHECK_FALSE(h.ui.textField("name", rect, text));   // release se kuch nahi hota
        NOVA_CHECK_STR_EQ(text, "novaA");
        h.end();

        // '\b' text me aaye to bhi delete
        h.input.addText(std::string("x") + '\b');
        h.begin();
        NOVA_CHECK_TRUE(h.ui.textField("name", rect, text));
        NOVA_CHECK_STR_EQ(text, "novaA");
        h.end();

        // Enter -> focus chhod do, text waisa hi
        h.input.pressKey(Key::Enter);
        h.begin();
        NOVA_CHECK_FALSE(h.ui.textField("name", rect, text));
        NOVA_CHECK_FALSE(h.ui.isFocused(fieldId));
        NOVA_CHECK_STR_EQ(text, "novaA");
        h.end();
        h.input.releaseKey(Key::Enter);
        h.begin();
        h.ui.textField("name", rect, text);
        h.end();

        // focus ke bahar type karna -> kuch nahi
        h.input.addText("zzz");
        h.begin();
        NOVA_CHECK_FALSE(h.ui.textField("name", rect, text));
        NOVA_CHECK_STR_EQ(text, "novaA");
        h.end();

        // dobara focus, phir bahar click -> focus gaya
        h.moveTo(20.0f, 18.0f);
        h.press();
        h.begin();
        h.ui.textField("name", rect, text);
        h.end();
        h.release();
        h.begin();
        h.ui.textField("name", rect, text);
        NOVA_CHECK_TRUE(h.ui.isFocused(fieldId));
        h.end();

        h.moveTo(190.0f, 50.0f);
        h.press();
        h.begin();
        h.ui.textField("name", rect, text);
        NOVA_CHECK_FALSE(h.ui.isFocused(fieldId));
        h.end();
        h.release();
        h.begin();
        h.ui.textField("name", rect, text);
        h.end();

        // field ka background + border canvas par
        Harness hd(200, 60);
        std::string other;
        hd.begin();
        hd.ui.textField("name", rect, other);
        NOVA_CHECK_TRUE(hd.canvas.pixel(15, 18) == hd.ui.theme().field);
        NOVA_CHECK_TRUE(hd.canvas.pixel(10, 18) == hd.ui.theme().fieldBorder);
        hd.end();
    }

    // ============================================================
    //  progressBar — ratio clamp + pixels
    // ============================================================
    {
        Harness h(120, 40);
        const UiRect rect(0.0f, 0.0f, 100.0f, 10.0f);

        h.begin();
        NOVA_CHECK_NEAR(h.ui.progressBar(rect, 25.0f, 100.0f), 0.25f, 1e-5f);
        NOVA_CHECK_TRUE(h.canvas.pixel(10, 5) == h.ui.theme().accent);   // bhara hua
        NOVA_CHECK_TRUE(h.canvas.pixel(80, 5) == h.ui.theme().track);    // khaali
        h.end();

        h.canvas.clear(kTransparent);
        h.begin();
        NOVA_CHECK_NEAR(h.ui.progressBar(rect, 500.0f, 100.0f), 1.0f, 1e-5f);   // clamp up
        NOVA_CHECK_TRUE(h.canvas.pixel(80, 5) == h.ui.theme().accent);
        h.end();

        h.canvas.clear(kTransparent);
        h.begin();
        NOVA_CHECK_NEAR(h.ui.progressBar(rect, -20.0f, 100.0f), 0.0f, 1e-5f);   // clamp down
        NOVA_CHECK_TRUE(h.canvas.pixel(10, 5) == h.ui.theme().track);
        h.end();

        h.canvas.clear(kTransparent);
        h.begin();
        NOVA_CHECK_NEAR(h.ui.progressBar(rect, 50.0f, 0.0f), 0.0f, 1e-5f);      // max 0
        h.end();

        // health bar — apna rang
        h.canvas.clear(kTransparent);
        const Rgba red(255, 0, 0, 255);
        h.begin();
        NOVA_CHECK_NEAR(h.ui.progressBar(rect, 50.0f, 100.0f, red), 0.5f, 1e-5f);
        NOVA_CHECK_TRUE(h.canvas.pixel(20, 5) == red);
        NOVA_CHECK_TRUE(h.canvas.pixel(80, 5) == h.ui.theme().track);
        h.end();

        // default maxValue = 1
        h.canvas.clear(kTransparent);
        h.begin();
        NOVA_CHECK_NEAR(h.ui.progressBar(rect, 0.5f), 0.5f, 1e-5f);
        h.end();
    }

    // ============================================================
    //  menu — vertical list, click wala index, selected highlight
    // ============================================================
    {
        Harness h(160, 120);
        const UiRect area(10.0f, 10.0f, 100.0f, 72.0f);
        const std::vector<std::string> items{"New", "Load", "Quit"};

        // koi click nahi -> -1, par items draw hote hain
        h.moveTo(2.0f, 2.0f);
        h.begin();
        NOVA_CHECK_EQ(h.ui.menu("main", area, items, 0, 24.0f), -1);
        NOVA_CHECK_GT(countOpaqueIn(h.canvas, 10, 10, 110, 82), 0);
        h.end();

        // doosre item par click -> 1
        h.moveTo(30.0f, 40.0f);
        h.press();
        h.begin();
        NOVA_CHECK_EQ(h.ui.menu("main", area, items, 0, 24.0f), -1);   // press par nahi
        h.end();
        h.release();
        h.begin();
        NOVA_CHECK_EQ(h.ui.menu("main", area, items, 0, 24.0f), 1);
        h.end();

        // teesre item par click -> 2
        h.moveTo(30.0f, 70.0f);
        h.press();
        h.begin();
        h.ui.menu("main", area, items, 0, 24.0f);
        h.end();
        h.release();
        h.begin();
        NOVA_CHECK_EQ(h.ui.menu("main", area, items, 0, 24.0f), 2);
        h.end();

        // list ke bahar click -> -1
        h.moveTo(150.0f, 110.0f);
        h.press();
        h.begin();
        NOVA_CHECK_EQ(h.ui.menu("main", area, items, 0, 24.0f), -1);
        h.end();
        h.release();
        h.begin();
        NOVA_CHECK_EQ(h.ui.menu("main", area, items, 0, 24.0f), -1);
        h.end();

        // selected item par accent ki dhaari
        Harness hs(160, 120);
        hs.begin();
        hs.ui.menu("main", area, items, 2, 24.0f);
        NOVA_CHECK_TRUE(hs.canvas.pixel(11, 60) == hs.ui.theme().accent);
        NOVA_CHECK_TRUE(hs.canvas.pixel(11, 20) != hs.ui.theme().accent);
        hs.end();

        // khaali list / galat itemHeight -> -1
        h.begin();
        NOVA_CHECK_EQ(h.ui.menu("main", area, {}, 0, 24.0f), -1);
        NOVA_CHECK_EQ(h.ui.menu("main", area, items, 0, 0.0f), -1);
        h.end();
    }

    // ============================================================
    //  focus / active state helpers + endFrame ka safety net
    // ============================================================
    {
        Harness h(100, 40);
        const UiRect rect(10.0f, 10.0f, 60.0f, 20.0f);

        h.begin();
        h.ui.setFocus(uiId("x"));
        NOVA_CHECK_TRUE(h.ui.isFocused(uiId("x")));
        h.ui.clearFocus();
        NOVA_CHECK_EQ(h.ui.focusId(), kNoUiId);
        NOVA_CHECK_FALSE(h.ui.isFocused(uiId("x")));
        NOVA_CHECK_FALSE(h.ui.isFocused(kNoUiId));        // "koi id nahi" kabhi focused nahi
        NOVA_CHECK_FALSE(h.ui.isHot(kNoUiId));
        NOVA_CHECK_FALSE(h.ui.isActive(kNoUiId));
        h.end();

        // dabaya hua button, phir widget gayab -> endFrame active saaf kar deta hai
        h.moveTo(20.0f, 20.0f);
        h.press();
        h.begin();
        h.ui.button("tmp", rect, "Tmp");
        NOVA_CHECK_TRUE(h.ui.isActive(uiId("tmp")));
        h.input.setMouseButton(MouseButton::Left, false);   // chhod diya, par widget ab frame me nahi
        h.ui.endFrame();                                    // widget ke bina frame khatam
        NOVA_CHECK_EQ(h.ui.activeId(), kNoUiId);
        h.input.beginFrame();

        h.begin();
        h.ui.clearState();
        NOVA_CHECK_EQ(h.ui.hotId(), kNoUiId);
        NOVA_CHECK_EQ(h.ui.activeId(), kNoUiId);
        NOVA_CHECK_EQ(h.ui.focusId(), kNoUiId);
        h.end();
    }

NOVA_TEST_END()
