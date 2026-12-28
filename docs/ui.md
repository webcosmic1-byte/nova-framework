# Game UI

Header: `#include <nova/Game/Ui.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Immediate-mode UI — buttons, checkbox, slider, text field, progress bar, panel aur
menu, sab `nova::Canvas` par pixels ki tarah draw hote hain. Koi widget tree nahi
hoti: har frame tum widgets dobara banate ho aur `UiContext` sirf yaad rakhta hai
ki is waqt kaun *hot*, kaun *active* aur kaun *focus* me hai.

Koi SDL / OpenGL / window system nahi chahiye — isliye unit test me `Canvas` +
`Input` haath me bana ke seedha check kar sakte ho.

| Type | Kya hai |
|---|---|
| `nova::UiId` | widget ki pehchaan (naam ka hash). `kNoUiId` = "koi nahi" |
| `nova::uiId(name)` | `"play"` -> `UiId` (wahi naam = wahi id) |
| `nova::UiRect` | UI ka rectangle (floats, pixels) — `contains`/`center`/`inset` |
| `nova::UiTheme` | rang: panel, text, button, hover, active, accent, track, focus... |
| `nova::UiAlign` | text ka align — `Left` / `Center` / `Right` |
| `nova::UiContext` | poora UI state + saare widgets |

## Jaldi shuru

```cpp
#include <nova/Game.hpp>

nova::UiContext ui;
nova::Canvas canvas(320, 180);
nova::Input input;

float volume = 0.5f;
bool soundOn = true;
std::string name;

// har frame:
ui.beginFrame(input, canvas, dt);                       // dt optional (default 1/60)

ui.panel(nova::UiRect(8, 8, 200, 140));
ui.label(nova::UiRect(16, 16, 180, 16), "Nova UI");

if (ui.button("play", nova::UiRect(16, 40, 100, 24), "Play")) {
    // is frame me click hua
}
ui.checkbox("sound", nova::UiRect(16, 70, 140, 16), "Sound", soundOn);
ui.slider("volume", nova::UiRect(16, 92, 140, 16), volume, 0.0f, 1.0f);
ui.textField("name", nova::UiRect(16, 114, 140, 16), name);
ui.progressBar(nova::UiRect(16, 134, 140, 8), volume, 1.0f);

ui.endFrame();
input.beginFrame();                                     // input ka apna frame reset
```

Widget ka id string bhi chalega (`"play"`) ya pehle se bana hua `UiId`
(`nova::uiId("play")`) — dono ka hash same hai.

## Frame ka chakkar

```cpp
ui.beginFrame(input, canvas, dt);   // frame shuru — hot reset hota hai, time badhta hai
// ... widgets ...
ui.endFrame();                      // frame khatam
```

- `beginFrame()` ke baad hi widgets kuch draw karte hain. Frame ke bahar (ya
  `endFrame()` ke baad) koi widget khaali default return karta hai — koi crash nahi.
- `dt` negative ya 0 ho to 0 maana jaata hai (`time()` kabhi peeche nahi jaata).
- `inFrame()`, `hasCanvas()`, `time()`, `deltaTime()`, `frameCount()` se frame ki
  haalat pata chalti hai.
- `endFrame()` ek safety net bhi lagata hai: agar active widget ke saath mouse hi
  chhod diya gaya (widget gayab ho gaya) to active state saaf ho jaati hai.

`input.beginFrame()` (input ka apna reset) tum khud `ui.endFrame()` ke baad bulao —
`UiContext` input ke pressed/released flags ko chhoota nahi.

## hot / active / focus

| Naam | Matlab |
|---|---|
| **hot** | is frame mouse jis widget ke upar hai (`hotId()`, `isHot(id)`) |
| **active** | jo dabaya ja raha hai — button dabaya, slider drag (`activeId()`, `isActive(id)`) |
| **focus** | keyboard wala focus, textField click karne par (`focusId()`, `isFocused(id)`) |

```cpp
ui.hotId(); ui.activeId(); ui.focusId();
ui.isHot(id); ui.isActive(id); ui.isFocused(id);
ui.setFocus(id); ui.clearFocus(); ui.clearState();     // teeno khaali
```

Mouse helpers: `ui.mouseOver(rect)` (is frame mouse rect ke andar hai?) aur
`ui.mouseClicked(rect)` (is frame rect ke andar left click hua?).

## Theme

```cpp
ui.setTheme(nova::UiTheme::light());     // default = UiTheme::dark()
ui.theme().accent = nova::Rgba(255, 0, 255, 255);   // ek rang badlo
```

| Field | Kis cheez ka rang |
|---|---|
| `panel`, `panelBorder` | panel ka background + 1px line |
| `text`, `textMuted` | normal text, disabled / hint text |
| `button`, `buttonHover`, `buttonActive`, `buttonDisabled` | button ke chaar rang |
| `buttonText` | button ka text |
| `accent` | tick, selection, slider/progress ka bhara hua hissa, menu ki dhari |
| `track` | slider / progress bar ka khaali background |
| `focus` | focus ring |
| `field`, `fieldBorder`, `caret` | text field ka background, line, cursor |

## Widgets

### label

```cpp
ui.label(nova::UiRect(16, 16, 180, 16), "Score: 100");
ui.label(rect, "Centre", nova::UiAlign::Center);            // beech me
ui.label(rect, "Right", nova::UiAlign::Right);              // daayein
ui.label(rect, "Laal", nova::Rgba(255, 0, 0, 255));         // apna rang
```

Text rect ke andar vertically beech me baithta hai (8x8 `BitmapFont` se).
Text canvas ke bahar clip ho jaata hai (canvas ka apna rule).

### button

```cpp
bool clicked = ui.button("play", nova::UiRect(16, 40, 100, 24), "Play");
bool clicked2 = ui.button("quit", rect, "Quit", false);      // enabled = false
```

Return `true` sirf us frame me jab **press aur release dono** button ke andar hue.
Press karne par `active` + `focus` milta hai, release par click (agar release bhi
rect ke andar hua), warna active saaf ho jaata hai. `enabled = false` wala button
na hot hota hai, na click, aur uska rang `buttonDisabled` hota hai.

### checkbox

```cpp
bool soundOn = false;
if (ui.checkbox("sound", nova::UiRect(16, 70, 140, 16), "Sound", soundOn)) {
    // value badli
}
```

Click se `value` toggle hoti hai aur return `true`. Tick `accent` rang se bharta hai.

### slider

```cpp
float volume = 0.5f;
ui.slider("volume", nova::UiRect(16, 92, 140, 16), volume, 0.0f, 1.0f);
```

- Click karte hi mouse ka x seedha value me badal jaata hai (track ke left = min,
  right = max), phir drag karte jaao.
- `value` ko hamesha `[minValue, maxValue]` me clamp karta hai — bahar se aayi
  galat value bhi theek ho jaati hai.
- Return `true` us frame jab value badli.
- `maxValue <= minValue` ho to kuch nahi hota (false).
- Bina click ke mouse hilane se value nahi badalti.

### textField

```cpp
std::string name;
if (ui.textField("name", nova::UiRect(16, 114, 140, 16), name)) {
    // text badla
}
```

- Click se focus, bahar click se focus gaya.
- Focus me ho to `Input::text()` ke printable characters jud jaate hain, `\b`
  (ya `Key::Backspace`) se aakhri akshar udta hai.
- `Key::Enter` ya `Key::Escape` focus chhod dete hain.
- Focus me ho to text ke baad ek 1px caret dikhta hai (aadhe second on/off).

### progressBar / health bar

```cpp
float ratio = ui.progressBar(nova::UiRect(16, 134, 140, 8), health, 100.0f);
ui.progressBar(rect, health, 100.0f, nova::Rgba(220, 40, 40, 255));   // laal health bar
```

`value / maxValue` ko 0..1 me clamp karke bharta hai aur wahi ratio return karta
hai. `maxValue <= 0` ho to ratio 0. Default `maxValue` = 1.0f (0..1 wale values).

### panel

```cpp
ui.panel(nova::UiRect(8, 8, 200, 140));                 // theme ke rang
ui.panel(rect, nova::Rgba(0, 0, 0, 180), nova::Rgba(255, 255, 255, 255));
```

Background + 1px border. `panel` ke baad hi uske andar ke widgets banao.

### menu

```cpp
int selected = 0;
int clicked = ui.menu("main", nova::UiRect(10, 10, 120, 72),
                      {"New", "Load", "Quit"}, selected, 24.0f);
if (clicked >= 0) {
    // clicked = kaunsa item (0 se shuru)
}
```

Vertical list of buttons — har item ka apna id (`main#0`, `main#1`, ...) hota hai.
Return = click hua index, warna `-1`. `selected` wale item par `accent` ki 3px
dhari lagti hai. `itemHeight` default 24.

## Poora example (canvas ko console par dekhna)

```cpp
nova::Canvas canvas(64, 32);
nova::Input input;
nova::UiContext ui;

input.setMousePosition(20.0f, 20.0f);
input.setMouseButton(nova::MouseButton::Left, true);

ui.beginFrame(input, canvas, 1.0f / 60.0f);
const bool clicked = ui.button("play", nova::UiRect(8, 8, 48, 16), "Play");
ui.endFrame();

clicked;                      // false — abhi sirf dabaya hai
canvas.pixel(10, 10);         // button ka rang (buttonActive)
```

Agla frame `input.beginFrame()` ke baad `input.setMouseButton(..., false)` karke
wahi button banao — tab `clicked == true` milega.

## Tips

- Widget ka id har frame **wahi** rakho (`"play"`, `"volume"`), warna hot/active/
  focus har frame kho jaayega.
- Ek hi id do widgets ko na do — state share ho jaayegi.
- Har widget ka rect doosre widget se na takrane do; jo baad me banega wo upar
  draw hoga aur (agar mouse wahan hai to) hot bhi wahi banega.
- Rect khaali (`w <= 0` ya `h <= 0`) ho to widget kuch nahi karta.
