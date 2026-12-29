#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include "register_audio.h"
#include <Wire.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "resistive_touch.h"
#include <Preferences.h>
#include <ctype.h>
#include <cstring>
#include "board.h"
#include "keyboard.h"
#include "catalog_admin.h"
#include "product_icons.h"
#include "language.h"
#include "ui_fonts.h"

Arduino_DataBus *bus = new Arduino_HWSPI(Board::LcdDc, Board::LcdCs,
                                        Board::LcdClock, Board::LcdMosi, Board::LcdMiso);
Arduino_GFX *display = new Arduino_ST7796(bus, Board::LcdReset, Board::LcdRotation, false);
constexpr int ScreenWidth = 320, ScreenHeight = 170;
class ReleasableCanvas final : public Arduino_Canvas {
public:
    using Arduino_Canvas::Arduino_Canvas;

    void release() {
        free(_framebuffer);
        _framebuffer = nullptr;
    }
};

ReleasableCanvas canvas(ScreenWidth, ScreenHeight, display);
ResistiveTouch touch;
constexpr int PanelWidth = 480, PanelHeight = 320;
constexpr int ViewportTop = (PanelHeight - ScreenHeight * 3 / 2) / 2;
// Draw the catalog directly on the LCD to leave the framebuffer heap to Wi-Fi.
class CatalogDisplay final : public Arduino_GFX {
public:
    CatalogDisplay() : Arduino_GFX(ScreenWidth, ScreenHeight) {}

    bool begin(int32_t) override { return true; }

    void writePixelPreclipped(int16_t x, int16_t y, uint16_t color) override {
        writeFillRectPreclipped(x, y, 1, 1, color);
    }

    void writeFillRectPreclipped(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override {
        const int left = x * 3 / 2;
        const int top = y * 3 / 2;
        display->fillRect(left, ViewportTop + top, (x + w) * 3 / 2 - left, (y + h) * 3 / 2 - top, color);
    }
};

CatalogDisplay catalogDisplay;
Arduino_GFX *gfx = display;
bool canvasReady = false;
const ProductIcon *nativeIcon = nullptr;
fs::File nativePhoto;
bool photoDisplayed = false;
int nativeIconLeft = 0, nativeIconTop = 0;
Keyboard keyboard;
CatalogAdmin catalog;
RegisterAudio audio;

constexpr uint16_t Cream = 0xff79, Forest = 0x2ba6, White = 0xffff;
constexpr uint16_t Red = 0xf986, Orange = 0xfd42, Blue = 0x34fb, Green = 0x65a8;
constexpr uint16_t Colors[] = {Red, Orange, Blue, Green};
constexpr uint32_t MaxEntry = 99999;
constexpr uint32_t MaxTotalCents = 99999900;
struct ReceiptLine {
    char name[25] = {};
    uint32_t cents = 0;
    uint16_t quantity = 0;
};

constexpr size_t ReceiptCapacity = CatalogCapacity + 2;
constexpr uint8_t ReceiptRows = 3, ProductsPerPage = 9;
constexpr char CategoryKeys[] = "FPLC";
struct Sale {
    uint32_t total = 0;
    uint32_t entry = 0, lastPrice = 0;
    uint16_t items = 0;
    uint8_t nextProduct[4] = {};
    const Product *product = nullptr;
    ReceiptLine receipt[ReceiptCapacity];
    uint8_t receiptCount = 0, receiptPage = 0;
    bool entering = false, paid = false;
};

enum class View { Sale, Volume, Keys, Games, Game, Setup, Controls, Catalog, ProductPicker };
enum class PowerMode { Awake, ScreenOff, Suspended };
enum class GameKind { Find, Numbers, Pay };
enum class GameFeedback { Ready, Correct, Retry, Complete };
constexpr uint8_t GameGoal = 5;
struct GameState {
    GameKind kind = GameKind::Find;
    GameFeedback feedback = GameFeedback::Ready;
    const Product *target = nullptr;
    uint8_t number = 0, score = 0;
    uint8_t choices[3] = {};
    uint32_t advanceAt = 0, voiceAt = 0;
};
Sale sale, previousSale;

struct DisplayRecovery {
    uint32_t marker;
    alignas(Sale) uint8_t sales[2][sizeof(Sale)];
    uint16_t tracks[2];
};
constexpr uint32_t DisplayRecoveryMarker = 0x43414E56;
RTC_NOINIT_ATTR DisplayRecovery displayRecovery;

void saveSaleForDisplayRestart() {
    const Sale *sales[] = {&sale, &previousSale};
    for (size_t i = 0; i < 2; ++i) {
        Sale snapshot = *sales[i];
        displayRecovery.tracks[i] = snapshot.product ? snapshot.product->track : 0;
        snapshot.product = nullptr;
        memcpy(displayRecovery.sales[i], &snapshot, sizeof(snapshot));
    }
    displayRecovery.marker = DisplayRecoveryMarker;
}

bool restoreSaleAfterDisplayRestart() {
    const bool restoring = esp_reset_reason() == ESP_RST_SW &&
                           displayRecovery.marker == DisplayRecoveryMarker;
    displayRecovery.marker = 0;
    if (!restoring) return false;

    Sale *sales[] = {&sale, &previousSale};
    for (size_t i = 0; i < 2; ++i) {
        memcpy(sales[i], displayRecovery.sales[i], sizeof(Sale));
        if (!displayRecovery.tracks[i]) continue;
        for (uint8_t category = 0; category < 4; ++category) {
            uint8_t cursor = 0;
            const size_t count = catalog.countInCategory(category);
            for (size_t index = 0; index < count; ++index) {
                const Product *product = catalog.nextProduct(category, cursor);
                if (product->track == displayRecovery.tracks[i]) {
                    sales[i]->product = product;
                    break;
                }
            }
            if (sales[i]->product) break;
        }
    }
    return true;
}
GameState game;
View view = View::Sale;
View volumeReturnView = View::Sale;
View setupReturnView = View::Sale;
uint8_t pickerCategory = 0, pickerPage = 0;
PowerMode powerMode = PowerMode::Awake;
int batteryPercent = -1;
uint16_t batteryMillivolts = 0;
uint32_t lastBatteryRead = 0;
uint8_t volume = 8;
uint16_t screenOffSeconds = Board::ScreenOffDelayMs / 1000;
uint16_t suspendSeconds = Board::SuspendDelayMs / 1000;
Language language = Language::Spanish;
Preferences preferences;
bool preferencesReady = false;
bool catalogStartFailed = false;
enum class NetworkPanel { Status, List, Name, Password };
NetworkPanel networkPanel = NetworkPanel::Status;
String touchNetwork, touchPassword;
int16_t touchScanResult = -2;
uint8_t networkPage = 0, keyboardPage = 0;
bool showPassword = false, touchNetworkError = false;
bool audioReady = false, touchHeld = false, dirty = true;
bool audioStarted = false, welcomePending = true;
bool checkoutSpeaking = false;
bool keyboardReady = false, demoActive = false;
uint32_t nextFrame = 0, welcomeAt = 0, demoNext = 0;
uint32_t lastActivity = 0;
uint8_t animation = 0, demoStep = 0;
bool suppressWakeKey = false;
uint8_t setupFirstCorner = 0, setupTouchCorner = 0;
uint32_t setupCornerAt = 0;
int touchStartX = 0, touchStartY = 0, touchLastX = 0, touchLastY = 0;
uint32_t touchLastSeen = 0;
bool touchConsumed = false;

struct NativeLabel {
    const UiFont *font;
    int16_t x, baseline;
    uint16_t color;
    char value[48];
};
NativeLabel nativeLabels[48];
uint8_t nativeLabelCount = 0;

void play(uint16_t track) {
    if (checkoutSpeaking && audio.isPlaying()) return;
    checkoutSpeaking = false;
    if (audioStarted) audio.play(track + 1000 * static_cast<uint8_t>(language));
}

void announceCheckout() {
    if (!audioStarted) return;
    uint16_t tracks[RegisterAudio::MaxSequence];
    size_t count = 0;
    const uint16_t offset = 1000 * static_cast<uint8_t>(language);
    auto append = [&](uint16_t track) { tracks[count++] = track + offset; };

    // Audio clips 60-89 are 0-29, 90-96 are the remaining tens,
    // and 100-108 are the Spanish/Catalan hundreds.
    auto appendGroup = [&](uint32_t number) {
        uint32_t hundreds = number / 100;
        uint32_t rest = number % 100;
        if (hundreds) {
            if (language == Language::English) {
                append(60 + hundreds);
                append(54); // hundred
            } else if (language == Language::Spanish && hundreds == 1 && rest) {
                append(55); // ciento
            } else {
                append(99 + hundreds);
            }
        }
        if (!rest && hundreds) return;
        if (rest < 30) {
            append(60 + rest);
        } else {
            append(90 + rest / 10 - 3);
            if (rest % 10) {
                if (language == Language::Spanish) append(56); // y
                append(60 + rest % 10);
            }
        }
    };

    uint32_t euros = sale.total / 100;
    append(50); // The amount to pay is...
    uint32_t thousands = euros / 1000;
    if (thousands) {
        if (thousands != 1 || language == Language::English) appendGroup(thousands);
        append(53);
    }
    if (euros % 1000 || !euros) appendGroup(euros % 1000);
    append(euros == 1 ? 51 : 52);
    append(2); // Shopping complete.
    checkoutSpeaking = audio.playSequence(tracks, count);
}

const char *tr(Text id) {
    return translate(id, language);
}

const char *productName(const Product &product) {
    if (product.track) return translatedProduct(product.track, language);
    const auto *name = reinterpret_cast<const unsigned char *>(
        catalog.nameFor(product, static_cast<uint8_t>(language)));
    // The LCD font has ASCII glyphs. Preserve the full UTF-8 name in the catalog.
    constexpr char Latin1[] = "AAAAAA?CEEEEIIII?NOOOOO??UUUUY??aaaaaa?ceeeeiiii?nooooo??uuuuy?y";
    static char displayName[sizeof(Product::name)];
    size_t index = 0;
    while (*name && index + 1 < sizeof(displayName)) {
        const unsigned char c = *name++;
        if (c == 0xc3 && *name >= 0x80 && *name <= 0xbf) displayName[index++] = Latin1[*name++ - 0x80];
        else if (c == 0xc2 && *name >= 0x80 && *name <= 0xbf) displayName[index++] = *name++ == 0xb7 ? '.' : ' ';
        else displayName[index++] = c < 0x80 ? c : '?';
    }
    displayName[index] = 0;
    return displayName;
}

void loadSettings() {
    preferencesReady = preferences.begin("caja", false);
    if (!preferencesReady) return;
    screenOffSeconds = constrain(preferences.getUShort("off_s", screenOffSeconds), 30, 600);
    suspendSeconds = constrain(preferences.getUShort("sleep_s", suspendSeconds),
                               screenOffSeconds + 30, 1800);
    volume = constrain(preferences.getUChar("volume", volume), 0, 15);
    language = static_cast<Language>(constrain(preferences.getUChar("lang", 0), 0, 2));
}

void saveSettings() {
    if (!preferencesReady) return;
    preferences.putUShort("off_s", screenOffSeconds);
    preferences.putUShort("sleep_s", suspendSeconds);
    preferences.putUChar("volume", volume);
    preferences.putUChar("lang", static_cast<uint8_t>(language));
}

void selectLanguage(Language selected) {
    if (language == selected) return;
    language = selected;
    if (audioStarted) audio.stop();
    saveSettings();
    dirty = true;
}

void adjustSetting(uint8_t row, int direction) {
    if (row == 0) {
        screenOffSeconds = constrain(static_cast<int>(screenOffSeconds) + direction * 30, 30, 600);
        if (suspendSeconds < screenOffSeconds + 30) suspendSeconds = screenOffSeconds + 30;
    } else if (row == 1) {
        suspendSeconds = constrain(static_cast<int>(suspendSeconds) + direction * 60,
                                   screenOffSeconds + 30, 1800);
    } else {
        volume = constrain(static_cast<int>(volume) + direction, 0, 15);
        if (audioStarted) audio.volume(volume);
    }
    saveSettings();
    dirty = true;
}

bool setupRestartConfirmation = false;

void toggleSetup() {
    setupRestartConfirmation = false;
    setupFirstCorner = 0;
    setupTouchCorner = 0;
    if (view == View::Setup) view = setupReturnView;
    else {
        setupReturnView = view;
        view = View::Setup;
    }
    dirty = true;
}

// Returns true when the input only woke the device, before any purchase action.
bool recordActivity() {
    lastActivity = millis();
    if (powerMode == PowerMode::Awake) return false;
    if (powerMode == PowerMode::Suspended) {
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
        digitalWrite(Board::LcdBacklight, LOW);
        gpio_hold_dis(static_cast<gpio_num_t>(Board::LcdBacklight));
        display->displayOn();
        display->setRotation(Board::LcdRotation);
        display->invertDisplay(Board::LcdInverted);
    }
    powerMode = PowerMode::Awake;
    lastActivity = millis();
    if (demoActive) demoNext = lastActivity + 1000;
    if (view == View::Game) {
        if (game.advanceAt) game.advanceAt = lastActivity + 700;
        if (game.voiceAt) game.voiceAt = lastActivity + 500;
    }
    dirty = true;
    return true;
}

void updatePower(uint32_t now) {
    uint32_t idleMs = now - lastActivity;
    if (powerMode == PowerMode::Awake && idleMs >= screenOffSeconds * 1000UL) {
        setupFirstCorner = 0;
        setupTouchCorner = 0;
        digitalWrite(Board::LcdBacklight, LOW);
        if (audioStarted) audio.stop();
        powerMode = PowerMode::ScreenOff;
        Serial.println("Energia=pantalla_apagada");
    }
    if (powerMode == PowerMode::ScreenOff && idleMs >= suspendSeconds * 1000UL) {
        display->displayOff();
        gpio_hold_en(static_cast<gpio_num_t>(Board::LcdBacklight));
        esp_sleep_enable_timer_wakeup(Board::SuspendPollUs);
        powerMode = PowerMode::Suspended;
        Serial.println("Energia=suspension");
    }
}

void waitDuringRest() {
    if (powerMode == PowerMode::Suspended) {
        // The onboard touch controller and GPIO expander have no connected wake IRQ.
        // Wake briefly on the RTC timer to scan them, and sleep again if untouched.
        if (esp_light_sleep_start() == ESP_OK) return;
    }
    // Poll briefly between sleep intervals.
    delay(20);
}

void resetSale() {
    sale.total = 0;
    sale.entry = 0;
    sale.lastPrice = 0;
    sale.items = 0;
    sale.product = nullptr;
    sale.entering = sale.paid = false;
    sale.receiptCount = sale.receiptPage = 0;
}

void add(uint32_t cents, const char *name) {
    if (sale.total + cents > MaxTotalCents || sale.items >= 999) return;
    size_t row = 0;
    while (row < sale.receiptCount && strcmp(sale.receipt[row].name, name) != 0) ++row;
    if (row == sale.receiptCount) {
        if (row >= ReceiptCapacity) return;
        ++sale.receiptCount;
        sale.receipt[row] = {};
        strlcpy(sale.receipt[row].name, name, sizeof(sale.receipt[row].name));
    }
    sale.receipt[row].cents += cents;
    ++sale.receipt[row].quantity;
    sale.total += cents;
    ++sale.items;
    sale.receiptPage = row / ReceiptRows;
}

size_t pickerPageCount() {
    return max(size_t(1), (catalog.countInCategory(pickerCategory) + ProductsPerPage - 1) / ProductsPerPage);
}

void pickProduct(const Product *product) {
    if (!product) return;
    sale.product = product;
    sale.lastPrice = sale.entering ? sale.entry * 100u : product->cents;
    add(sale.lastPrice, productName(*product));
    sale.entering = false;
    sale.entry = 0;
    view = View::Sale;
    if (product->track) {
        play(product->track);
    } else if (audioStarted && !(checkoutSpeaking && audio.isPlaying())) {
        const uint32_t sound = catalog.soundFor(*product, static_cast<uint8_t>(language));
        if (sound) {
            checkoutSpeaking = false;
            audio.playCustom(sound);
        }
    }
    dirty = true;
}

void handleKey(char key, bool automatic = false) {
    welcomePending = false;
    if (sale.paid) {
        resetSale();
        if (key == 'T') {
            view = View::Sale;
            dirty = true;
            return;
        }
    }
    const char *category = key ? strchr(CategoryKeys, key) : nullptr;
    if (category) {
        const uint8_t index = category - CategoryKeys;
        if (automatic) {
            pickProduct(catalog.nextProduct(index, sale.nextProduct[index]));
        } else {
            if (view == View::ProductPicker && pickerCategory == index) pickerPage = (pickerPage + 1) % pickerPageCount();
            else pickerPage = 0;
            pickerCategory = index;
            view = View::ProductPicker;
            dirty = true;
        }
        return;
    }
    if (view == View::ProductPicker && key >= '1' && key <= '9') {
        uint8_t index = pickerPage * ProductsPerPage + key - '1';
        if (index < catalog.countInCategory(pickerCategory)) pickProduct(catalog.nextProduct(pickerCategory, index));
        return;
    }
    if (view == View::ProductPicker && key == '0') {
        view = View::Sale;
        dirty = true;
        return;
    }
    view = View::Sale;
    if (key >= '0' && key <= '9') {
        const uint32_t next = sale.entry * 10 + key - '0';
        if (next <= MaxEntry) {
            sale.entry = next;
            sale.entering = true;
            sale.product = nullptr;
            play(10 + key - '0');
        }
    } else if (key == 'T') {
        if (sale.entering) add(sale.entry * 100u, tr(Text::ManualItem));
        sale.entering = false;
        sale.entry = 0;
        sale.paid = true;
        sale.product = nullptr;
        announceCheckout();
    } else {
        return;
    }
    dirty = true;
}

void toggleDemo() {
    demoActive = !demoActive;
    if (demoActive) {
        previousSale = sale;
        sale = Sale{};
        demoStep = 0;
        demoNext = millis() + 1000;
        welcomePending = false;
    } else {
        sale = previousSale;
    }
    view = View::Sale;
    dirty = true;
}

uint16_t gameTargetTrack() {
    return game.kind == GameKind::Find ? game.target->track : 10 + game.number;
}

void prepareRound(bool speak) {
    if (game.kind != GameKind::Numbers) {
        constexpr size_t count = sizeof(Products) / sizeof(Products[0]);
        size_t index = random(count);
        if (&Products[index] == game.target) index = (index + 1) % count;
        game.target = &Products[index];
        game.number = game.target->cents / 100;
    } else {
        uint8_t previous = game.number;
        game.number = random(10);
        if (game.score && game.number == previous) game.number = (game.number + 1) % 10;
    }
    if (game.kind == GameKind::Pay) {
        game.choices[0] = 1;
        game.choices[1] = 2;
        game.choices[2] = 3;
    } else if (game.kind == GameKind::Numbers) {
        game.choices[0] = game.number;
        game.choices[1] = (game.number + random(1, 10)) % 10;
        do {
            game.choices[2] = (game.number + random(1, 10)) % 10;
        } while (game.choices[2] == game.choices[1]);
        for (int i = 2; i > 0; --i) {
            int j = random(i + 1);
            uint8_t saved = game.choices[i];
            game.choices[i] = game.choices[j];
            game.choices[j] = saved;
        }
    }
    game.feedback = GameFeedback::Ready;
    game.advanceAt = 0;
    game.voiceAt = 0;
    if (speak) play(gameTargetTrack());
    dirty = true;
}

void startGame(GameKind kind) {
    welcomePending = false;
    game = GameState{};
    game.kind = kind;
    view = View::Game;
    prepareRound(false);
    play(40 + static_cast<uint8_t>(kind));
    constexpr uint16_t promptDurations[3][3] = {
        {4700, 2500, 4300}, {2750, 1600, 2050}, {4500, 2400, 4500}
    };
    game.voiceAt = millis() + promptDurations[static_cast<uint8_t>(language)][static_cast<uint8_t>(kind)];
}

void showGames() {
    game.voiceAt = 0;
    if (audioStarted) audio.stop();
    view = View::Games;
    dirty = true;
}

void toggleGames() {
    if (demoActive) toggleDemo();
    if (view == View::Game || view == View::Games) {
        game.voiceAt = 0;
        if (audioStarted) audio.stop();
        view = View::Sale;
        dirty = true;
    } else {
        showGames();
    }
}

void handleGameKey(char key) {
    if (view == View::Games) {
        if (key >= '1' && key <= '3') startGame(static_cast<GameKind>(key - '1'));
        else if (key == 'T') toggleGames();
        return;
    }
    if (key == 'T') {
        showGames();
        return;
    }
    if (game.feedback == GameFeedback::Complete) {
        startGame(game.kind);
        return;
    }
    if (game.feedback != GameFeedback::Ready) return;
    bool correct;
    if (game.kind == GameKind::Find) {
        constexpr char categories[] = "FPLC";
        const char *selected = strchr(categories, key);
        if (!selected || !key) return;
        correct = selected - categories == game.target->category;
    } else {
        if (key < '0' || key > '9') return;
        correct = key - '0' == game.number;
    }
    game.voiceAt = 0;
    if (correct) {
        ++game.score;
        game.feedback = game.score == GameGoal ? GameFeedback::Complete : GameFeedback::Correct;
        play(game.score == GameGoal ? 45 : 43);
    } else {
        game.feedback = GameFeedback::Retry;
        play(44);
    }
    game.advanceAt = game.feedback == GameFeedback::Complete ? 0 :
                     millis() + (game.feedback == GameFeedback::Correct ? 1800 : 2400);
    dirty = true;
}

void updateGame(uint32_t now) {
    if (view != View::Game) return;
    if (game.voiceAt && static_cast<int32_t>(now - game.voiceAt) >= 0) {
        game.voiceAt = 0;
        play(gameTargetTrack());
    }
    if (!game.advanceAt || static_cast<int32_t>(now - game.advanceAt) < 0) return;
    if (game.feedback == GameFeedback::Correct) {
        prepareRound(true);
    } else {
        game.feedback = GameFeedback::Ready;
        game.advanceAt = 0;
        dirty = true;
    }
}

void handleRealKey(char key) {
    if (view == View::Setup) {
        if (key == 'T') toggleSetup();
        else if (key == '0') selectLanguage(static_cast<Language>((static_cast<uint8_t>(language) + 1) % 3));
        else if (key == '7' || key == '9') adjustSetting(0, key == '9' ? 1 : -1);
        else if (key == '4' || key == '6') adjustSetting(1, key == '6' ? 1 : -1);
        else if (key == '1' || key == '3') adjustSetting(2, key == '3' ? 1 : -1);
        return;
    }
    if (view == View::Volume) view = volumeReturnView;
    if (view == View::Game || view == View::Games) {
        handleGameKey(key);
        return;
    }
    if (demoActive) toggleDemo();
    handleKey(key);
}

void runDemo(uint32_t now) {
    if (!demoActive || view != View::Sale ||
        static_cast<int32_t>(now - demoNext) < 0) return;
    if (audio.isPlaying()) return;
    // All fourteen products, a manual price, checkout and return to the welcome screen.
    constexpr char sequence[] = "FPLCFPLCFPLCFC4FTT";
    char key = sequence[demoStep];
    handleKey(key, true);
    demoStep = (demoStep + 1) % (sizeof(sequence) - 1);
    demoNext = now + (key == 'T' ? 3500 : 2100);
}

const UiFont &fontFor(uint8_t size) {
    return UiFonts[size <= 6 ? max(1, int(size))-1 : 6];
}

const UiGlyph &glyphFor(const UiFont &font, unsigned char c) {
    return font.glyphs[c >= 32 && c <= 126 ? c-32 : '?' - 32];
}

int nativeTextWidth(const char *text, uint8_t size) {
    const UiFont &font = fontFor(size);
    int width = 0;
    for (; *text; ++text) width += glyphFor(font, *text).advance;
    return width;
}

int viewportHeight() {
    return view == View::ProductPicker ? PanelHeight : ScreenHeight * 3 / 2;
}

void label(int x, int y, const char *value, uint8_t size, uint16_t color) {
    if (canvasReady && nativeLabelCount < sizeof(nativeLabels)/sizeof(nativeLabels[0])) {
        NativeLabel &entry = nativeLabels[nativeLabelCount++];
        entry.font = &fontFor(size);
        entry.x = x * 3 / 2;
        entry.baseline = y * viewportHeight() / ScreenHeight + entry.font->capHeight;
        entry.color = color;
        strncpy(entry.value, value, sizeof(entry.value)-1);
        entry.value[sizeof(entry.value)-1] = '\0';
        return;
    }
    gfx->setTextSize(size);
    gfx->setTextColor(color);
    gfx->setCursor(x, y);
    gfx->print(value);
}

void centeredLabel(int x, int width, int y, const char *value, uint8_t size, uint16_t color) {
    while (size > 1 && (canvasReady ? nativeTextWidth(value, size) * 2 / 3 : int(strlen(value))*6*size) > width-4) --size;
    int textWidth = canvasReady ? (nativeTextWidth(value, size)*2+2)/3 : strlen(value)*6*size;
    label(x + (width - textWidth) / 2, y, value, size, color);
}

uint16_t mixColor(uint16_t bg, uint16_t fg, uint8_t alpha) {
    if (alpha == 0) return bg;
    if (alpha == 15) return fg;
    int r = (((bg >> 11)&31)*(15-alpha)+((fg >> 11)&31)*alpha+7)/15;
    int g = (((bg >> 5)&63)*(15-alpha)+((fg >> 5)&63)*alpha+7)/15;
    int b = ((bg&31)*(15-alpha)+(fg&31)*alpha+7)/15;
    return (r<<11)|(g<<5)|b;
}

void renderNativeTextRow(int y, uint16_t *target) {
    for (uint8_t i=0; i<nativeLabelCount; ++i) {
        const NativeLabel &entry = nativeLabels[i];
        const UiFont &font = *entry.font;
        int relativeY = y-entry.baseline;
        if (relativeY < -font.ascent || relativeY >= font.descent) continue;
        int pen = entry.x;
        for (const char *c=entry.value; *c; ++c) {
            const UiGlyph &glyph = glyphFor(font,*c);
            int row = relativeY - glyph.yOffset;
            if (row >= 0 && row < glyph.height) {
                for (int col=0; col<glyph.width; ++col) {
                    int x=pen+glyph.xOffset+col;
                    if (x<0 || x>=PanelWidth) continue;
                    uint32_t pixel = row*glyph.width+col;
                    uint8_t alpha = (font.bitmap[glyph.offset+pixel/2] >> ((pixel%2)*4)) & 15;
                    if (alpha) target[x]=mixColor(target[x],entry.color,alpha);
                }
            }
            pen += glyph.advance;
        }
    }
}

void button(int x, int y, int width, int height, const char *value, uint8_t size,
            uint16_t background, uint16_t foreground) {
    gfx->fillRoundRect(x+1, y+3, width-1, height-2, 9, mixColor(background, 0, 4));
    gfx->fillRoundRect(x, y, width, height-3, 9, background);
    gfx->drawRoundRect(x+1, y+1, width-2, height-5, 8, mixColor(background, White, 3));
    while (size > 1 && (canvasReady ? nativeTextWidth(value, size)*2/3 : int(strlen(value))*6*size) > width-8) --size;
    int textHeight = canvasReady ? (fontFor(size).capHeight*2+2)/3 : size*8;
    centeredLabel(x, width, y + (height - 3 - textHeight) / 2, value, size, foreground);
}

void money(char *buffer, size_t size, uint32_t cents) {
    snprintf(buffer, size, "%lu", static_cast<unsigned long>(cents / 100));
}

void drawNativeIcon(const ProductIcon *icon, int x, int y) {
    if (!icon) return;
    if (canvasReady) {
        nativeIcon = icon;
        nativeIconLeft = x * 3 / 2 - IconSize / 2;
        nativeIconTop = y * 3 / 2 - IconSize / 2;
    } else {
        constexpr int LogicalIconSize = 96;
        uint16_t row[LogicalIconSize], decoded[IconSize];
        for (int sy = 0; sy < LogicalIconSize; ++sy) {
            icon->decodeRow(sy * 3 / 2, decoded);
            for (int sx = 0; sx < LogicalIconSize; ++sx) {
                row[sx] = decoded[sx * 3 / 2];
            }
            gfx->draw16bitRGBBitmap(x - LogicalIconSize / 2, y - LogicalIconSize / 2 + sy,
                                    row, LogicalIconSize, 1);
        }
    }
}

void mascot(int x, int y, int offset) {
    drawNativeIcon(productIcon(0), x, y+offset);
}

void drawProduct(const Product &p, int x, int y) {
    const uint32_t image = catalog.imageFor(p);
    if (!CatalogAdmin::isPhoto(image)) {
        drawNativeIcon(productIcon(image), x, y);
        return;
    }
    const ProductIcon *fallback = productIcon(p.track);
    fs::File photo = CatalogAdmin::openPhoto(image);
    if (!photo) {
        drawNativeIcon(fallback, x, y);
        return;
    }
    if (canvasReady) {
        drawNativeIcon(fallback, x, y);
        nativePhoto = photo;
        photoDisplayed = true;
    } else {
        constexpr int LogicalSize = 96;
        uint16_t row[LogicalSize], pixels[IconSize];
        for (int sy = 0; sy < LogicalSize; ++sy) {
            if (!photo.seek((sy * 3 / 2) * sizeof(pixels)) ||
                photo.read(reinterpret_cast<uint8_t *>(pixels), sizeof(pixels)) != sizeof(pixels)) {
                drawNativeIcon(fallback, x, y);
                return;
            }
            for (int sx = 0; sx < LogicalSize; ++sx) row[sx] = pixels[sx * 3 / 2];
            gfx->draw16bitRGBBitmap(x - LogicalSize / 2, y - LogicalSize / 2 + sy, row, LogicalSize, 1);
        }
    }
}


constexpr char TouchKeys[] = "789C456F123P0T L";

void drawTouchKeys() {
    const char *names[] = {"7", "8", "9", tr(Text::Cereal), "4", "5", "6", tr(Text::Fruit),
                           "1", "2", "3", tr(Text::Bread), "0", tr(Text::Total), "", tr(Text::Dairy)};
    constexpr uint8_t categoryOrder[] = {3, 0, 1, 2};
    for (uint8_t i = 0; i < 16; ++i) {
        if (TouchKeys[i] == ' ') continue;
        uint16_t color = Forest;
        if (i % 4 == 3) color = Colors[categoryOrder[i / 4]];
        if (TouchKeys[i] == 'T') color = Orange;
        uint8_t size = strlen(names[i]) == 1 ? 3 : 2;
        button(4 + (i % 4) * 79, 37 + (i / 4) * 32, TouchKeys[i] == 'T' ? 155 : 76, 29,
               names[i], size, color, White);
    }
}

void drawAmount(uint32_t cents) {
    char value[12];
    money(value, sizeof(value), cents);
    uint8_t size = 9;
    while (size > 1 && (canvasReady ? nativeTextWidth(value,size)*2/3 : int(strlen(value))*6*size) > 160) --size;
    int textWidth = canvasReady ? (nativeTextWidth(value,size)*2+2)/3 : strlen(value)*6*size;
    label(303-textWidth, 44, value, size, Forest);
}

constexpr int GameChoiceX = 129, GameChoiceY = 62;
constexpr int GameCategoryWidth = 91, GameCategoryHeight = 37;

void drawGamesMenu() {
    button(12, 42, 296, 36, tr(Text::FindMenu), 2, Green, White);
    button(12, 83, 296, 36, tr(Text::NumbersMenu), 2, Blue, White);
    button(12, 124, 296, 36, tr(Text::PayMenu), 2, Orange, White);
}

void drawCategoryButton(uint8_t category, int x, int y) {
    const char *names[] = {tr(Text::Fruit), tr(Text::Bread), tr(Text::Dairy), tr(Text::Cereal)};
    gfx->fillRoundRect(x, y, GameCategoryWidth, GameCategoryHeight, 7, Colors[category]);
    int cx = x + 17, cy = y + 18;
    switch (category) {
        case 0:
            gfx->fillCircle(cx - 4, cy + 2, 8, White);
            gfx->fillCircle(cx + 4, cy + 2, 8, White);
            gfx->fillTriangle(cx, cy - 8, cx + 3, cy - 14, cx + 11, cy - 11, White);
            break;
        case 1:
            gfx->fillRoundRect(cx - 11, cy - 7, 22, 14, 6, White);
            gfx->drawLine(cx - 4, cy - 5, cx - 7, cy + 3, Colors[category]);
            gfx->drawLine(cx + 4, cy - 5, cx + 1, cy + 3, Colors[category]);
            break;
        case 2:
            gfx->fillRect(cx - 7, cy - 4, 14, 15, White);
            gfx->fillTriangle(cx - 7, cy - 4, cx + 7, cy - 4, cx + 3, cy - 11, White);
            break;
        case 3:
            gfx->drawLine(cx, cy - 12, cx, cy + 12, White);
            for (int dy = -9; dy <= 6; dy += 7) {
                gfx->fillTriangle(cx, cy + dy + 5, cx - 7, cy + dy, cx, cy + dy, White);
                gfx->fillTriangle(cx, cy + dy + 5, cx + 7, cy + dy, cx, cy + dy, White);
            }
            break;
    }
    centeredLabel(x + 32, GameCategoryWidth - 32, y + 14, names[category], 1, White);
}

void drawProgress() {
    if (game.feedback == GameFeedback::Correct) {
        centeredLabel(125, 190, 141, tr(Text::Correct), 2, Forest);
    } else if (game.feedback == GameFeedback::Retry) {
        centeredLabel(125, 190, 141, tr(Text::Retry), 2, Orange);
    }
    for (uint8_t i = 0; i < GameGoal; ++i) {
        int x = 170 + i * 22;
        if (i < game.score) gfx->fillCircle(x, 164, 4, Green);
        else gfx->drawCircle(x, 164, 4, Forest);
    }
}

void drawGame() {
    if (game.feedback == GameFeedback::Complete) {
        mascot(62, 92, 0);
        centeredLabel(125, 190, 42, tr(Text::Complete), 3, Forest);
        centeredLabel(125, 190, 75, tr(Text::FiveOfFive), 3, Forest);
        button(128, 113, 90, 43, tr(Text::Again), 2, Green, White);
        button(223, 113, 90, 43, tr(Text::Menu), 2, Forest, White);
        return;
    }
    if (game.kind == GameKind::Numbers) {
        char number[] = {static_cast<char>('0' + game.number), 0};
        centeredLabel(0, 126, 54, number, 9, Forest);
        centeredLabel(125, 190, 39, tr(Text::NumberPrompt), 1, Forest);
    } else {
        drawProduct(*game.target, 62, 86);
        centeredLabel(0, 124, 140, productName(*game.target), 2, Colors[game.target->category]);
        if (game.kind == GameKind::Find) {
            centeredLabel(125, 190, 39, tr(Text::FindPrompt), 1, Forest);
        } else {
            char price[14];
            snprintf(price, sizeof(price), tr(Text::PayPrompt), game.number);
            centeredLabel(125, 190, 39, price, 2, Forest);
        }
    }
    if (game.kind == GameKind::Find) {
        for (uint8_t i = 0; i < 4; ++i) {
            drawCategoryButton(i, GameChoiceX + (i % 2) * 96, GameChoiceY + (i / 2) * 40);
        }
    } else {
        for (uint8_t i = 0; i < 3; ++i) {
            char number[] = {static_cast<char>('0' + game.choices[i]), 0};
            int x = 129 + i * 62;
            if (game.kind == GameKind::Pay) {
                gfx->fillCircle(x + 28, 99, 27, Orange);
                gfx->drawCircle(x + 28, 99, 23, White);
                centeredLabel(x, 56, 83, number, 4, White);
            } else {
                button(x, 73, 56, 58, number, 4, Blue, White);
            }
        }
    }
    drawProgress();
}

constexpr int SetupRowY[] = {36, 69, 102, 135};
constexpr int SetupRestartX = 105, SetupWebX = 207, SetupExitX = 258;
constexpr int RestartCancelX = 24, RestartConfirmX = 174;
constexpr int RestartButtonY = 98, RestartButtonWidth = 122, RestartButtonHeight = 38;

void drawSetup() {
    label(10, 7, tr(Text::Setup), 2, Forest);
    if (setupRestartConfirmation) {
        centeredLabel(0, ScreenWidth, 59, tr(Text::RestartPrompt), 2, Forest);
        button(RestartCancelX, RestartButtonY, RestartButtonWidth, RestartButtonHeight,
               tr(Text::Cancel), 2, Forest, White);
        button(RestartConfirmX, RestartButtonY, RestartButtonWidth, RestartButtonHeight,
               tr(Text::Restart), 2, Red, White);
        return;
    }
    button(SetupRestartX, 4, 96, 27, tr(Text::Restart), 2, Red, White);
    button(SetupWebX, 4, 45, 27, "WEB", 2, Green, White);
    button(SetupExitX, 4, 56, 27, tr(Text::Exit), 2, Forest, White);
    const char *names[] = {tr(Text::Screen), tr(Text::Sleep), tr(Text::Volume)};
    const uint16_t seconds[] = {screenOffSeconds, suspendSeconds};
    for (uint8_t row = 0; row < 3; ++row) {
        int y = SetupRowY[row];
        label(8, y + 7, names[row], 2, Forest);
        char value[8];
        if (row < 2) {
            snprintf(value, sizeof(value), "%u:%02u", seconds[row] / 60, seconds[row] % 60);
        } else {
            snprintf(value, sizeof(value), "%u", volume);
        }
        centeredLabel(122, 79, y + 7, value, 2, Forest);
        button(206, y, 48, 29, "-", 3, Forest, White);
        button(265, y, 48, 29, "+", 3, Forest, White);
    }
    label(8, SetupRowY[3] + 7, tr(Text::LanguageName), 2, Forest);
    const char *codes[] = {"ES", "CA", "EN"};
    for (uint8_t i = 0; i < 3; ++i) {
        button(127 + i * 64, SetupRowY[3], 58, 29, codes[i], 2,
               static_cast<uint8_t>(language) == i ? Green : Forest, White);
    }
}

constexpr uint16_t Card = 0xffde;

void pageHint(bool menu) {
    gfx->fillRoundRect(82, 153, 156, 16, 8, mixColor(Cream, Forest, 3));
    centeredLabel(82,156,156,tr(menu ? Text::SwipeSale : Text::SwipeMenu),1,Forest);
    int x = menu ? 96 : 224;
    gfx->drawLine(x,161,x+(menu ? -4 : 4),157,Forest);
    gfx->drawLine(x,161,x+(menu ? -4 : 4),165,Forest);
}

void controlIcon(uint8_t type, int x, int y) {
    if (type == 0) {
        if (demoActive) gfx->fillRoundRect(x-9,y-9,18,18,3,White);
        else gfx->fillTriangle(x-7,y-12,x-7,y+12,x+11,y,White);
    } else if (type == 1) {
        for (int r=0;r<3;++r) for(int c=0;c<3;++c) gfx->fillRoundRect(x-11+c*8,y-11+r*8,6,6,2,White);
    } else if (type == 2) {
        gfx->fillRoundRect(x-15,y-8,30,17,7,White);
        gfx->fillRect(x-9,y-4,3,10,Green);
        gfx->fillRect(x-12,y-1,9,3,Green);
        gfx->fillCircle(x+7,y-2,2,Green); gfx->fillCircle(x+10,y+3,2,Green);
    } else {
        gfx->fillRect(x-12,y-5,7,10,White);
        gfx->fillTriangle(x-5,y-5,x+4,y-12,x+4,y+12,White);
        gfx->fillTriangle(x-5,y-5,x-5,y+5,x+4,y+12,White);
        gfx->drawLine(x+9,y-7,x+12,y-3,White);
        gfx->drawLine(x+12,y-3,x+12,y+3,White);
        gfx->drawLine(x+12,y+3,x+9,y+7,White);
    }
}

void drawControls() {
    label(12,6,tr(Text::Controls),3,Forest);
    button(238,4,76,28,tr(Text::Sale),2,Forest,White);
    const char *names[] = {demoActive ? tr(Text::Stop) : tr(Text::Demo), tr(Text::Keys), tr(Text::Games), tr(Text::Volume)};
    const uint16_t accents[] = {Orange, Blue, Green, Forest};
    for (uint8_t i=0;i<4;++i) {
        int x=7+(i%2)*156, y=38+(i/2)*56;
        gfx->fillRoundRect(x+2,y+3,149,50,10,mixColor(Cream,Forest,3));
        gfx->fillRoundRect(x,y,149,49,10,White);
        gfx->drawRoundRect(x,y,149,49,10,mixColor(White,accents[i],4));
        gfx->fillCircle(x+25,y+24,18,accents[i]);
        controlIcon(i,x+25,y+24);
        centeredLabel(x+46,100,y+17,names[i],2,Forest);
    }
    button(82, 150, 156, 19, tr(Text::Setup), 1, Forest, White);
}

void updateBattery(uint32_t now) {
    if (now - lastBatteryRead < 10000) return;
    lastBatteryRead = now;
    uint32_t total = 0;
    for (int i = 0; i < 12; ++i) total += analogReadMilliVolts(Board::BatteryAdc);
    uint16_t measured = (total + 3) / 6; // Average the ADC samples and undo the 2:1 divider.
    int level = -1;
    if (measured >= 2800 && measured <= 4350) {
        batteryMillivolts = batteryMillivolts ? (3u * batteryMillivolts + measured + 2) / 4 : measured;
        // Approximate a single-cell Li-ion discharge curve from terminal voltage.
        constexpr int volts[] = {3300, 3600, 3700, 3800, 3900, 4000, 4200};
        constexpr int levels[] = {0, 10, 25, 50, 70, 85, 100};
        level = 100;
        for (size_t i = 1; i < sizeof(volts) / sizeof(volts[0]); ++i) {
            if (batteryMillivolts > volts[i]) continue;
            level = map(max<int>(volts[0], batteryMillivolts), volts[i-1], volts[i], levels[i-1], levels[i]);
            break;
        }
    } else {
        batteryMillivolts = 0;
    }
    if (level != batteryPercent && view == View::Sale) dirty = true;
    batteryPercent = level;
}

void drawBattery() {
    constexpr int x = 278, y = 16;
    gfx->drawRoundRect(x, y, 22, 12, 3, Forest);
    gfx->fillRect(x + 22, y + 4, 2, 4, Forest);
    if (batteryPercent < 0) {
        gfx->drawFastHLine(x + 7, y + 6, 8, Forest);
        return;
    }
    uint16_t color = batteryPercent <= 15 ? Red : batteryPercent <= 30 ? Orange : Green;
    int width = (18 * batteryPercent + 99) / 100;
    if (width > 0) gfx->fillRect(x + 2, y + 2, width, 8, color);
    char percent[6];
    snprintf(percent, sizeof(percent), "%d%%", batteryPercent);
    centeredLabel(241, 36, y + 2, percent, 1, Forest);
}

constexpr int PickerCellWidth = 102;
constexpr int PickerLeft = 5, PickerTop = 26, PickerColumnStep = 104;
constexpr int ThumbWidth = 50, ThumbHeight = 40;
constexpr int PickerBackX = 236, PickerBackY = 1, PickerBackWidth = 80, PickerBackHeight = 23;

int pickerRowStep() {
    return pickerPageCount() > 1 ? 42 : 47;
}

void drawThumbnail(const Product &product, int x, int y) {
    constexpr int Margin = 6, SourceSize = IconSize - 2 * Margin;
    const uint32_t image = catalog.imageFor(product);
    fs::File photo = CatalogAdmin::openPhoto(image);
    const ProductIcon *icon = productIcon(CatalogAdmin::isPhoto(image) ? product.track : image);
    uint16_t pixels[IconSize], thumbRow[ThumbWidth];
    for (int row = 0; row < ThumbHeight; ++row) {
        const int source = Margin + row * SourceSize / ThumbHeight;
        if (!photo || !photo.seek(source * sizeof(pixels)) ||
            photo.read(reinterpret_cast<uint8_t *>(pixels), sizeof(pixels)) != sizeof(pixels)) {
            photo.close();
            icon->decodeRow(source, pixels);
        }
        for (int col = 0; col < ThumbWidth; ++col) thumbRow[col] = pixels[Margin + col * SourceSize / ThumbWidth];
        gfx->draw16bitRGBBitmap(x, y + row, thumbRow, ThumbWidth, 1);
    }
}

void drawProductPicker() {
    const Text headings[] = {Text::Fruit, Text::Bread, Text::Dairy, Text::Cereal};
    label(8, 3, tr(headings[pickerCategory]), 2, Forest);
    button(PickerBackX, PickerBackY, PickerBackWidth, PickerBackHeight, tr(Text::Back), 1, Forest, White);
    const int rowStep = pickerRowStep(), cellHeight = rowStep - 1;
    size_t count = catalog.countInCategory(pickerCategory);
    uint8_t cursor = pickerPage * ProductsPerPage;
    for (uint8_t i = 0; i < ProductsPerPage && cursor < count; ++i) {
        const Product *product = catalog.nextProduct(pickerCategory, cursor);
        const int x = PickerLeft + (i % 3) * PickerColumnStep;
        const int y = PickerTop + (i / 3) * rowStep;
        gfx->fillRoundRect(x, y, PickerCellWidth, cellHeight, 6, Card);
        drawThumbnail(*product, x + 4, y + (cellHeight - ThumbHeight) / 2);
        gfx->fillEllipse(x + 13, y + 12, 12, 10, White);
        gfx->fillEllipse(x + 13, y + 12, 11, 9, Forest);
        char digit[] = {static_cast<char>('1' + i), 0};
        centeredLabel(x + 2, 22, y + 6, digit, 2, White);
        const char *name = productName(*product);
        char shortName[14];
        strlcpy(shortName, name, sizeof(shortName));
        while (shortName[0] && (canvasReady ? nativeTextWidth(shortName, 1) * 2 / 3 : strlen(shortName) * 6) > 48)
            shortName[strlen(shortName) - 1] = 0;
        centeredLabel(x + 54, 46, y + cellHeight / 2 - 9, shortName, 1, Forest);
        char price[14];
        snprintf(price, sizeof(price), "%lu EUR", static_cast<unsigned long>(product->cents / 100));
        centeredLabel(x + 54, 46, y + cellHeight / 2 + 5, price, 1, Forest);
    }
    if (!count) centeredLabel(0, 320, 73, tr(Text::NoProducts), 2, Forest);
    if (pickerPageCount() > 1) {
        button(86, 153, 34, 17, "<", 1, Forest, White);
        button(200, 153, 34, 17, ">", 1, Forest, White);
        char page[12];
        snprintf(page, sizeof(page), "%u / %u", pickerPage + 1, static_cast<unsigned>(pickerPageCount()));
        centeredLabel(120, 80, 156, page, 1, Forest);
    }
}

void drawReceipt() {
    label(146, 17, tr(sale.paid ? Text::Paid : Text::Basket), 2, Forest);
    drawBattery();
    for (uint8_t line = 0; line < ReceiptRows; ++line) {
        const size_t row = sale.receiptPage * ReceiptRows + line;
        if (row >= sale.receiptCount) break;
        const auto &item = sale.receipt[row];
        char text[34], price[12];
        snprintf(text, sizeof(text), "%u x %s", item.quantity, item.name);
        while ((canvasReady ? nativeTextWidth(text, 1) * 2 / 3 : strlen(text) * 6) > 102) text[strlen(text)-1] = 0;
        money(price, sizeof(price), item.cents);
        label(146, 37 + line * 14, text, 1, Forest);
        centeredLabel(252, 52, 37 + line * 14, price, 1, Forest);
    }
    const unsigned pages = (sale.receiptCount + ReceiptRows - 1) / ReceiptRows;
    if (pages > 1) {
        char page[16];
        snprintf(page, sizeof(page), "<   %u / %u   >", sale.receiptPage + 1, pages);
        centeredLabel(146, 157, 83, page, 1, Forest);
    }
    gfx->drawFastHLine(146, 98, 156, mixColor(Card, Forest, 3));
    label(146, 105, "EUR", 1, Forest);
    char total[12];
    money(total, sizeof(total), sale.total);
    uint8_t size = 5;
    while (size > 1 && (canvasReady ? nativeTextWidth(total, size) * 2 / 3 : strlen(total) * size * 6) > 130) --size;
    centeredLabel(172, 132, 103, total, size, Forest);
}

constexpr uint8_t NetworksPerPage = 4;
constexpr int NetworkRowTop = 34, NetworkRowStep = 27;
constexpr int WifiKeyX = 5, WifiKeyY = 57, WifiKeyStepX = 31, WifiKeyStepY = 25;
constexpr char WifiKeys[][31] = {
    R"KEYS(qwertyuiopasdfghjkl zxcvbnm-_@)KEYS",
    R"KEYS(QWERTYUIOPASDFGHJKL ZXCVBNM._-)KEYS",
    R"KEYS(1234567890!@#$%&*+=?.,:;_-()/ )KEYS",
    R"KEYS("'<>[\]^`{|}~)KEYS"
};

void drawNetworkPanel() {
    if (networkPanel == NetworkPanel::List) {
        label(8, 8, "Redes Wi-Fi", 2, Forest);
        button(220, 4, 94, 26, tr(Text::Back), 1, Forest, White);
        const int count = constrain(touchScanResult, 0, 40);
        if (touchScanResult == -1) centeredLabel(0, 320, 70, "Buscando redes...", 2, Forest);
        else if (!count) centeredLabel(0, 320, 70, "Sin redes de 2.4 GHz", 2, Forest);
        for (int row = 0; row < NetworksPerPage; ++row) {
            const int index = networkPage * NetworksPerPage + row;
            if (index >= count) break;
            const String name = catalog.scannedName(index);
            button(8, NetworkRowTop + row * NetworkRowStep, 304, 24, name.c_str(), 2, Card, Forest);
        }
        button(8, 146, 80, 21, "BUSCAR", 1, Forest, White);
        button(94, 146, 74, 21, "MANUAL", 1, Forest, White);
        if (networkPage) button(210, 146, 46, 21, "<", 1, Forest, White);
        if ((networkPage + 1) * NetworksPerPage < count) button(264, 146, 46, 21, ">", 1, Forest, White);
        return;
    }

    const bool password = networkPanel == NetworkPanel::Password;
    label(8, 8, password ? "Clave Wi-Fi" : "Nombre Wi-Fi", 2, Forest);
    button(220, 4, 94, 26, tr(Text::Back), 1, Forest, White);
    if (password) button(154, 4, 61, 26, showPassword ? "OCULTAR" : "VER", 1, Forest, White);
    const String &value = password ? touchPassword : touchNetwork;
    char field[38];
    const size_t first = value.length() > 25 ? value.length() - 25 : 0;
    snprintf(field, sizeof(field), "%s", value.c_str() + first);
    if (password && !showPassword) memset(field, '*', strlen(field));
    button(8, 33, 304, 20, touchNetworkError ? "Revisa nombre o clave (8+)" : field, 1, Card, Forest);
    for (uint8_t i = 0; i < 30 && WifiKeys[keyboardPage][i]; ++i) {
        if (WifiKeys[keyboardPage][i] == ' ') continue;
        char key[] = {WifiKeys[keyboardPage][i], 0};
        button(WifiKeyX + (i % 10) * WifiKeyStepX, WifiKeyY + (i / 10) * WifiKeyStepY,
               28, 22, key, 2, Card, Forest);
    }
    const char *modes[] = {"abc", "ABC", "123", "#+="};
    button(5, 135, 57, 29, modes[keyboardPage], 2, Forest, White);
    button(67, 135, 62, 29, "ESPACIO", 1, Forest, White);
    button(134, 135, 57, 29, "BORRA", 1, Forest, White);
    button(197, 135, 116, 29, password ? "CONECTAR" : "SIGUIENTE", 1, Green, White);
}

void drawScreen() {
    nativeIcon = nullptr;
    nativePhoto.close();
    photoDisplayed = false;
    nativeLabelCount = 0;
    gfx->fillScreen(Cream);
    if (view == View::Catalog) {
        if (catalog.saving()) {
            centeredLabel(0, 320, 49, "Guardando producto...", 2, Forest);
            centeredLabel(0, 320, 95, "Espera la confirmacion en la web", 1, Forest);
            return;
        }
        if (networkPanel != NetworkPanel::Status) { drawNetworkPanel(); return; }
        button(220, 4, 94, 30, tr(Text::Sale), 2, Forest, White);
        if (catalog.active() && !catalog.connecting()) button(6, 4, 94, 30, "REDES", 2, Green, White);
        centeredLabel(0, 320, 38, "Wi-Fi", 2, Forest);
        if (catalogStartFailed) {
            centeredLabel(0, 320, 71, "Wi-Fi no disponible", 2, Forest);
            return;
        }
        const char *networkTitle = catalog.connecting() ? "Conectando..." :
            catalog.homeConnected() ? "Red local" : CatalogAdmin::Network;
        centeredLabel(0, 320, 61, networkTitle, 2, Forest);
        char key[24];
        snprintf(key, sizeof(key), catalog.homeConnected() ? "caja / %s" : "PIN: %s", catalog.password());
        centeredLabel(0, 320, 93, key, 2, Forest);
        centeredLabel(0, 320, 126, catalog.address(), 2, Forest);
        if (catalog.connectionFailed()) centeredLabel(0, 320, 151, "No se pudo conectar", 1, Red);
        return;
    }
    if (view == View::ProductPicker) {
        drawProductPicker();
        return;
    }
    if (view == View::Setup) {
        drawSetup();
        return;
    }
    if (view == View::Controls) {
        drawControls();
        return;
    }
    if (view == View::Sale) {
        gfx->fillRoundRect(136,11,178,139,14,mixColor(Cream,Forest,3));
        gfx->fillRoundRect(133,7,178,139,14,Card);
        gfx->drawRoundRect(133,7,178,139,14,mixColor(Card,Forest,3));
        if (sale.product) {
            drawProduct(*sale.product, 68, 69);
            centeredLabel(0,132,123,productName(*sale.product),2,Colors[sale.product->category]);
        } else {
            mascot(68, 69, 0);
            centeredLabel(0,132,123,sale.paid ? tr(Text::Thanks) : tr(Text::Hello),2,Forest);
        }
        if (sale.receiptCount && !sale.entering) {
            drawReceipt();
        } else {
            label(146,17,tr(sale.paid ? Text::Paid : sale.entering ? Text::Price : Text::Total),2,Forest);
            drawBattery();
            drawAmount(sale.entering ? sale.entry * 100u : sale.total);
            label(146,102,"EUR",2,Forest);
            if (sale.entering) label(146,124,tr(Text::ChooseItem),2,Forest);
        }
        pageHint(false);
        return;
    }

    button(4,4,86,28,tr(Text::Back),2,Forest,White);
    Text title = view == View::Keys ? Text::Keys : view == View::Volume ? Text::Volume : Text::Games;
    centeredLabel(93,220,8,tr(title),3,Forest);
    if (view == View::Volume) {
        button(25,82,72,64,"-",4,Forest,White);
        button(223,82,72,64,"+",4,Forest,White);
        char value[8];
        snprintf(value,sizeof(value),"%u",volume);
        centeredLabel(100,120,88,value,6,Forest);
        return;
    }
    if (view == View::Keys) drawTouchKeys();
    else if (view == View::Games) drawGamesMenu();
    else if (view == View::Game) drawGame();
}

// Preserve the original artwork proportions at 1.5x with a small RGB565
// buffer. A full 480x320 framebuffer would use too much RAM on ESP32-32E.
void flushScaled(int firstRow, int rowCount) {
    constexpr int RowsPerBand = 6;
    static uint16_t scaled[PanelWidth * RowsPerBand];
    const uint16_t *frame = canvas.getFramebuffer();
    const int height = viewportHeight(), top = (PanelHeight - height) / 2;
    const int first = (firstRow * height + ScreenHeight - 1) / ScreenHeight;
    const int end = ((firstRow + rowCount) * height + ScreenHeight - 1) / ScreenHeight;
    for (int y = first; y < end; y += RowsPerBand) {
        int rows = min(RowsPerBand, end-y);
        for (int r = 0; r < rows; ++r) {
            const uint16_t *source = frame + ((y + r) * ScreenHeight / height) * ScreenWidth;
            uint16_t *target = scaled + r * PanelWidth;
            for (int x = 0; x < PanelWidth; ++x) target[x] = source[x*2/3];
            int iconRow = y+r-nativeIconTop;
            if ((nativeIcon || nativePhoto) && iconRow >= 0 && iconRow < IconSize) {
                int left = max(0, nativeIconLeft);
                int right = min(PanelWidth, nativeIconLeft + IconSize);
                if (right > left) {
                    uint16_t decoded[IconSize];
                    if (nativePhoto) {
                        size_t position = iconRow * sizeof(decoded);
                        if ((nativePhoto.position() != position && !nativePhoto.seek(position)) ||
                            nativePhoto.read(reinterpret_cast<uint8_t *>(decoded), sizeof(decoded)) != sizeof(decoded)) {
                            nativePhoto.close();
                        }
                    }
                    if (!nativePhoto) nativeIcon->decodeRow(iconRow, decoded);
                    memcpy(target + left, decoded + left - nativeIconLeft,
                           (right-left) * sizeof(uint16_t));
                }
            }
            renderNativeTextRow(y+r,target);
        }
        display->draw16bitRGBBitmap(0, top + y, scaled, PanelWidth, rows);
    }
}

void presentScreen() {
    static bool wasPicker = false;
    const bool picker = view == View::ProductPicker;
    if (canvasReady && wasPicker && !picker) {
        display->fillRect(0, 0, PanelWidth, ViewportTop, Cream);
        const int bottom = ViewportTop + ScreenHeight * 3 / 2;
        display->fillRect(0, bottom, PanelWidth, PanelHeight - bottom, Cream);
    }
    wasPicker = picker;
    drawScreen();
    if (canvasReady) flushScaled(0, ScreenHeight);
    nativePhoto.close();
    digitalWrite(Board::LcdBacklight, HIGH);
    animation = 0;
    nextFrame = millis() + 100;
}

void printState() {
    char answer = '-';
    if (view == View::Game) {
        answer = game.kind == GameKind::Find ? "FPLC"[game.target->category] : '0' + game.number;
    }
    Serial.printf("Teclado=%s producto=%s unidades=%u total_centimos=%lu entrada=%u cobrado=%u demo=%u vista=%u buffer=%u energia=%u juego=%u puntos=%u respuesta=%c feedback=%u off_s=%u sleep_s=%u vol=%u lang=%u bateria_mv=%u bateria_pct=%d\n",
                  keyboardReady ? "OK" : "ERROR", sale.product ? sale.product->name : "-",
                  static_cast<unsigned>(sale.items), static_cast<unsigned long>(sale.total),
                  static_cast<unsigned>(sale.entry), static_cast<unsigned>(sale.paid),
                  static_cast<unsigned>(demoActive), static_cast<unsigned>(view),
                  static_cast<unsigned>(canvasReady), static_cast<unsigned>(powerMode),
                  static_cast<unsigned>(game.kind), game.score, answer,
                  static_cast<unsigned>(game.feedback), screenOffSeconds, suspendSeconds, volume,
                  static_cast<unsigned>(language), batteryMillivolts, batteryPercent);
}

void animate(uint32_t now) {
    if (!canvasReady || view != View::Sale ||
        static_cast<int32_t>(now - nextFrame) < 0) return;
    nextFrame = now + (sale.paid ? 400 : 100);
    if (!sale.paid) {
        if (sale.entering || photoDisplayed) return;
        // Clear and redraw only in RAM, so the LCD never shows an empty icon.
        gfx->fillRect(6, 12, 125, 108, Cream);
        constexpr int offsets[] = {0, 1, 2, 3, 2, 1, 0, -1, -2, -3, -2, -1};
        int offset = offsets[animation % (sizeof(offsets) / sizeof(offsets[0]))];
        nativeIcon = nullptr;
        if (sale.product) drawProduct(*sale.product, 68, 69 + offset);
        else mascot(68, 69, offset);
    } else {
        const int xs[] = {9, 124, 9, 124};
        const int ys[] = {25, 30, 106, 112};
        for (uint8_t i = 0; i < 4; ++i) {
            gfx->fillCircle(xs[i], ys[i], 4, Colors[(i + animation) % 4]);
        }
    }
    ++animation;
    flushScaled(12, 110);
}

bool readTouch(int &x, int &y) {
    int panelX, panelY;
    if (!touch.read(panelX, panelY)) return false;
    if (canvasReady || view == View::Catalog) {
        x = constrain(panelX * 2 / 3, 0, ScreenWidth - 1);
        const int height = viewportHeight(), top = (PanelHeight - height) / 2;
        y = constrain((panelY - top) * ScreenHeight / height, 0, ScreenHeight - 1);
    } else {
        x = constrain(panelX, 0, ScreenWidth - 1);
        y = constrain(panelY, 0, ScreenHeight - 1);
    }
    return true;
}

void toggleKeys() {
    if (demoActive) toggleDemo();
    view = view == View::Keys ? View::Sale : View::Keys;
    dirty = true;
}

void toggleVolume() {
    if (view == View::Volume) view = volumeReturnView;
    else {
        volumeReturnView = view;
        view = View::Volume;
    }
    dirty = true;
}

bool setupGesture(int x, int y, bool newTap) {
    // Inside Setup, the bottom-right corner belongs to the language selector.
    // Reserving it here would swallow some language-button presses.
    if (view != View::Sale && view != View::Controls) return false;
    uint8_t corner = 0;
    if (y >= ScreenHeight - 30) {
        if (x < 38) corner = 1;
        else if (x >= ScreenWidth - 38) corner = 2;
    }
    if (!corner) {
        setupTouchCorner = 0;
        if (newTap) setupFirstCorner = 0;
        return false;
    }
    // A fast second tap can arrive before a release sample is seen on this controller.
    if (newTap || setupTouchCorner != corner) {
        uint32_t now = millis();
        if (setupFirstCorner && corner != setupFirstCorner && now - setupCornerAt <= 4000) {
            toggleSetup();
        } else {
            setupFirstCorner = corner;
            setupCornerAt = now;
        }
    }
    setupTouchCorner = corner;
    return true;
}

void openSale();

void beginTouchScan() {
    networkPanel = NetworkPanel::List;
    networkPage = 0;
    catalog.scanNetworks();
    touchScanResult = catalog.scanResult();
    dirty = true;
}

void handleNetworkTouch(int x, int y) {
    if (x >= 220 && y < 31) {
        touchPassword = "";
        networkPanel = networkPanel == NetworkPanel::List ? NetworkPanel::Status : NetworkPanel::List;
        dirty = true;
        return;
    }
    if (networkPanel == NetworkPanel::List) {
        if (y >= 144) {
            if (x < 89) beginTouchScan();
            else if (x >= 94 && x < 168) {
                networkPanel = NetworkPanel::Name;
                touchNetwork = "";
                keyboardPage = 0;
            } else if (x >= 210 && x < 256 && networkPage) --networkPage;
            else if (x >= 264 && (networkPage + 1) * NetworksPerPage < constrain(touchScanResult, 0, 40)) ++networkPage;
        } else if (y >= NetworkRowTop && y < NetworkRowTop + NetworksPerPage * NetworkRowStep) {
            const int index = networkPage * NetworksPerPage + (y - NetworkRowTop) / NetworkRowStep;
            if (index < constrain(touchScanResult, 0, 40)) {
                touchNetwork = catalog.scannedName(index);
                if (!touchNetwork.isEmpty()) {
                    networkPanel = NetworkPanel::Password;
                    touchPassword = "";
                    keyboardPage = 0;
                    showPassword = false;
                }
            }
        }
        touchNetworkError = false;
        dirty = true;
        return;
    }

    const bool password = networkPanel == NetworkPanel::Password;
    String &value = password ? touchPassword : touchNetwork;
    touchNetworkError = false;
    if (password && x >= 154 && x < 215 && y < 31) showPassword = !showPassword;
    else if (y >= 135) {
        if (x < 62) keyboardPage = (keyboardPage + 1) % 4;
        else if (x < 129 && x >= 67 && value.length() < (password ? 64 : 32)) value += ' ';
        else if (x < 191 && x >= 134 && !value.isEmpty()) value.remove(value.length() - 1);
        else if (x >= 197) {
            if (password) {
                if (catalog.connectToNetwork(touchNetwork, touchPassword)) {
                    networkPanel = NetworkPanel::Status;
                    touchPassword = "";
                } else {
                    touchNetworkError = true;
                }
            } else if (!touchNetwork.isEmpty()) {
                networkPanel = NetworkPanel::Password;
                touchPassword = "";
                keyboardPage = 0;
                showPassword = false;
            } else {
                touchNetworkError = true;
            }
        }
    } else if (y >= WifiKeyY && y < WifiKeyY + 3 * WifiKeyStepY && x >= WifiKeyX) {
        const int col = (x - WifiKeyX) / WifiKeyStepX;
        const int i = (y - WifiKeyY) / WifiKeyStepY * 10 + col;
        if (col < 10 && i < static_cast<int>(strlen(WifiKeys[keyboardPage])) &&
            WifiKeys[keyboardPage][i] != ' ' && value.length() < (password ? 64 : 32)) value += WifiKeys[keyboardPage][i];
    }
    dirty = true;
}

void closeCatalog() {
    if (catalog.saving()) return;
    Serial.println("Catalogo: regreso a caja");
    catalog.stop();
    touchPassword = "";
    networkPanel = NetworkPanel::Status;
    if (catalog.takeDeletion()) {
        sale.product = nullptr;
        previousSale.product = nullptr;
        memset(previousSale.nextProduct, 0, sizeof(previousSale.nextProduct));
    }
    memset(sale.nextProduct, 0, sizeof(sale.nextProduct));

    // The TCP/IP task can still be releasing socket buffers after Wi-Fi stops.
    for (uint8_t attempt = 0; attempt < 8 && !canvasReady; ++attempt) {
        if (attempt) delay(50);
        canvasReady = canvas.begin(GFX_SKIP_OUTPUT_BEGIN);
    }
    if (!canvasReady) {
        Serial.println("Catalogo: reinicio para recuperar el buffer de pantalla");
        saveSaleForDisplayRestart();
        ESP.restart();
        return;
    }
    gfx = &canvas;
    Serial.println("Catalogo: buffer de pantalla recuperado");
    openSale();
    lastActivity = millis();
    dirty = true;
}

void handleSetupTouch(int x, int y) {
    if (setupRestartConfirmation) {
        if (y >= RestartButtonY && y < RestartButtonY + RestartButtonHeight) {
            if (x >= RestartCancelX && x < RestartCancelX + RestartButtonWidth) {
                setupRestartConfirmation = false;
                dirty = true;
            } else if (x >= RestartConfirmX && x < RestartConfirmX + RestartButtonWidth) {
                Serial.println("Ajustes: reinicio solicitado");
                ESP.restart();
            }
        }
        return;
    }
    if (x >= SetupRestartX && x < SetupRestartX + 96 && y < 35) {
        setupRestartConfirmation = true;
        dirty = true;
        return;
    }
    if (x >= SetupWebX && x < SetupWebX + 45 && y < 35) {
        if (audioStarted) audio.stop();
        networkPanel = NetworkPanel::Status;
        gfx = &catalogDisplay;
        canvasReady = false;
        canvas.release();
        display->fillScreen(Cream);
        catalogStartFailed = !catalog.start();
        Serial.printf("Catalogo WEB: heap=%u, bloque mayor=%u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
        view = View::Catalog;
        dirty = true;
        return;
    }
    if (x >= SetupExitX && y < 35) {
        toggleSetup();
        return;
    }
    for (uint8_t row = 0; row < 3; ++row) {
        if (y < SetupRowY[row] || y >= SetupRowY[row] + 29) continue;
        if (x >= 206 && x < 254) adjustSetting(row, -1);
        else if (x >= 265 && x < 313) adjustSetting(row, 1);
    }
    if (y >= SetupRowY[3] && y < SetupRowY[3] + 29) {
        for (uint8_t i = 0; i < 3; ++i) {
            int left = 127 + i * 64;
            if (x >= left && x < left + 58) selectLanguage(static_cast<Language>(i));
        }
    }
}

void handleGameTouch(int x, int y) {
    if (view == View::Games) {
        if (x >= 12 && x < 308) {
            for (uint8_t i = 0; i < 3; ++i) {
                if (y >= 42 + i * 41 && y < 78 + i * 41) startGame(static_cast<GameKind>(i));
            }
        }
        return;
    }
    if (game.feedback == GameFeedback::Complete) {
        if (y >= 113 && y < 156) {
            if (x >= 128 && x < 218) startGame(game.kind);
            else if (x >= 223 && x < 313) showGames();
        }
        return;
    }
    if (game.kind == GameKind::Find) {
        for (uint8_t i = 0; i < 4; ++i) {
            int left = GameChoiceX + (i % 2) * 96;
            int top = GameChoiceY + (i / 2) * 40;
            if (x >= left && x < left + GameCategoryWidth &&
                y >= top && y < top + GameCategoryHeight) {
                handleGameKey("FPLC"[i]);
            }
        }
    } else if (y >= 72 && y < 132) {
        for (uint8_t i = 0; i < 3; ++i) {
            int left = 129 + i * 62;
            if (x >= left && x < left + 56) handleGameKey('0' + game.choices[i]);
        }
    }
}

void openControls() {
    view = View::Controls;
    dirty = true;
}

void openSale() {
    view = View::Sale;
    if (demoActive) demoNext = millis() + 700;
    dirty = true;
}

void backFromView() {
    if (view == View::Volume) toggleVolume();
    else if (view == View::Game) showGames();
    else openControls();
}

void handleTap(int x, int y) {
    if (setupGesture(x,y,true)) return;
    if (view == View::ProductPicker) {
        const int rowStep = pickerRowStep();
        if (x >= PickerBackX && x < PickerBackX + PickerBackWidth &&
            y >= PickerBackY && y < PickerBackY + PickerBackHeight) handleKey('0');
        else if (y >= PickerTop && y < PickerTop + 3 * rowStep && x >= PickerLeft) {
            const int row = (y - PickerTop) / rowStep;
            const int col = (x - PickerLeft) / PickerColumnStep;
            if (col < 3) handleKey(static_cast<char>('1' + row * 3 + col));
        } else if (y >= 153 && pickerPageCount() > 1) {
            if (x >= 86 && x < 120 && pickerPage > 0) --pickerPage;
            else if (x >= 200 && x < 234 && pickerPage + 1 < pickerPageCount()) ++pickerPage;
            dirty = true;
        }
        return;
    }
    if (view == View::Catalog) {
        if (catalog.saving()) return;
        if (networkPanel != NetworkPanel::Status) handleNetworkTouch(x, y);
        else if (x >= 220 && y < 35) closeCatalog();
        else if (x < 104 && y < 35 && catalog.active() && !catalog.connecting()) beginTouchScan();
        lastActivity = millis();
        return;
    }
    if (view == View::Setup) {
        handleSetupTouch(x,y);
    } else if (view == View::Sale) {
        if (y >= 151 && x >= 70 && x < 250) openControls();
        else if (x >= 146 && y >= 78 && y < 98 && !sale.entering && sale.receiptCount > ReceiptRows) {
            if (x < 224 && sale.receiptPage > 0) --sale.receiptPage;
            else if (x >= 224 && (sale.receiptPage + 1) * ReceiptRows < sale.receiptCount) ++sale.receiptPage;
            dirty = true;
        }
        else if (!demoActive && sale.paid) { resetSale(); dirty = true; }
        else if (!demoActive && sale.entering && x >= 135) {
            sale.entry = 0; sale.entering = false; dirty = true;
        }
    } else if (view == View::Controls) {
        if (x >= SetupExitX && y < 35) { openSale(); return; }
        if (y >= 149 && x >= 82 && x < 238) { toggleSetup(); return; }
        if (y >= 38 && y < 143) {
            int row = (y-38)/56;
            int col = x >= 160 ? 1 : 0;
            int option = row*2+col;
            if (option == 0) toggleDemo();
            else if (option == 1) toggleKeys();
            else if (option == 2) toggleGames();
            else if (option == 3) toggleVolume();
        }
    } else if (y < 35 && x < 94) {
        backFromView();
    } else if (view == View::Volume && y >= 82 && y <= 146) {
        if (x < 100) adjustSetting(2,-1);
        if (x > 220) adjustSetting(2,1);
    } else if (view == View::Games || view == View::Game) {
        handleGameTouch(x,y);
    } else if (view == View::Keys && x >= 4 && x < 320 && y >= 37 && y < 165) {
        int row = (y-37)/32, col = (x-4)/79;
        if (row == 3 && col == 2) col = 1;
        if (col < 4 && row < 4 && TouchKeys[row*4+col] != ' ') handleRealKey(TouchKeys[row*4+col]);
    }
}

bool handleSwipe(int dx, int dy) {
    if (view == View::Sale && (dx < -45 || dy < -36)) { openControls(); return true; }
    if (view == View::Controls && (dx > 45 || dy > 36)) { openSale(); return true; }
    return false;
}

void pollTouch() {
    int x, y;
    uint32_t now = millis();
    if (readTouch(x,y)) {
        touchLastSeen = now;
        if (!touchHeld) {
            touchHeld = true;
            touchStartX = touchLastX = x;
            touchStartY = touchLastY = y;
            touchConsumed = recordActivity();
            if (touchConsumed) setupGesture(x,y,true);
        } else {
            recordActivity();
            touchLastX = x;
            touchLastY = y;
            if (!touchConsumed) touchConsumed = handleSwipe(x-touchStartX,y-touchStartY);
        }
        return;
    }
    // Brief contact losses on a resistive screen are not separate taps.
    if (!touchHeld || now-touchLastSeen < 65) return;
    touchHeld = false;
    if (!touchConsumed && abs(touchLastX-touchStartX) < 33 && abs(touchLastY-touchStartY) < 33) {
        if (view != View::Catalog || networkPanel == NetworkPanel::Status)
            Serial.printf("Tactil x=%d y=%d vista=%u\n",touchStartX,touchStartY,static_cast<unsigned>(view));
        handleTap(touchStartX,touchStartY);
    }
    setupTouchCorner = 0;
}

void setup() {
    Serial.begin(115200);
    Serial.printf("Arranque ESP32: motivo=%d\n", static_cast<int>(esp_reset_reason()));
    loadSettings();
    catalog.load(preferencesReady ? &preferences : nullptr);
    const bool resumedSale = restoreSaleAfterDisplayRestart();
    Wire.begin(Board::Sda, Board::Scl);
    Wire.setClock(100000);
    keyboardReady = keyboard.begin();
    touch.begin();
    pinMode(Board::LcdBacklight, OUTPUT);
    digitalWrite(Board::LcdBacklight, LOW);
    display->begin(40000000);
    display->invertDisplay(Board::LcdInverted);
    canvasReady = canvas.begin(GFX_SKIP_OUTPUT_BEGIN);
    if (canvasReady) gfx = &canvas;
    else Serial.println("No hay memoria para el buffer de la pantalla");
    display->fillScreen(Cream);
    digitalWrite(Board::LcdBacklight, HIGH);
    if (!touch.load()) {
        Serial.println("Calibracion tactil: sigue las cruces de la pantalla");
        touch.calibrate(*display);
        display->fillScreen(Cream);
    }
    if (Board::AudioEnabled) {
        audioReady = audio.begin();
        Serial.printf("Audio integrado: %s\n", audioReady ? "DAC listo" : "error DAC");
        if (audioReady) {
            audio.volume(volume);
            audioStarted = true;
            if (!resumedSale) welcomeAt = millis() + 300;
        }
    }
    analogSetPinAttenuation(Board::BatteryAdc, ADC_11db);
    lastBatteryRead = millis() - 10000;
    updateBattery(millis());
    presentScreen();
    lastActivity = millis();
    printState();
    dirty = false;
}

void loop() {
    uint32_t now = millis();
    if (welcomeAt && now >= welcomeAt) {
        welcomeAt = 0;
        if (welcomePending) play(1);
    }
    char physicalKey = keyboard.poll(now);
    if (keyboard.isPressed()) {
        if (recordActivity()) suppressWakeKey = true;
    } else {
        suppressWakeKey = false;
    }
    if (physicalKey && !suppressWakeKey) {
        if (view != View::Catalog) handleRealKey(physicalKey);
        else if (physicalKey == 'T') closeCatalog();
    }
    // USB serial provides the same commands before the physical keyboard is wired.
    while (Serial.available()) {
        char key = toupper(Serial.read());
        // Diagnostic shortcuts permit testing the idle stages without waiting.
        if (key == 'R') {
            recordActivity();
            audio.stop();
            touch.calibrate(*display);
            display->fillScreen(Cream);
            dirty = true;
            continue;
        }
        if (key == 'O' || key == 'S') {
            lastActivity = millis() - (key == 'O' ? screenOffSeconds : suspendSeconds) * 1000UL;
            continue;
        }
        if (view == View::Catalog) {
            if (key == 'T') closeCatalog();
            continue;
        }
        if (key == 0 || !strchr("0123456789FPLCTDKVGAM", key)) continue;
        if (recordActivity()) continue;
        if (key == 'D') toggleDemo();
        else if (key == 'K') toggleKeys();
        else if (key == 'V') toggleVolume();
        else if (key == 'G') toggleGames();
        else if (key == 'A') toggleSetup();
        else if (key == 'M') { if (view == View::Sale) openControls(); else openSale(); }
        else handleRealKey(key);
    }
    static uint32_t lastTouch = 0;
    if (now - lastTouch >= 20) {
        lastTouch = now;
        pollTouch();
    }
    now = millis();
    if (view == View::Catalog && catalog.active()) {
        if (catalog.poll()) closeCatalog();
        else {
            if (catalog.takeNetworkChange()) dirty = true;
            if (networkPanel == NetworkPanel::List) {
                const int16_t result = catalog.scanResult();
                if (result != touchScanResult) {
                    touchScanResult = result;
                    dirty = true;
                }
            }
        }
    } else {
        updatePower(now);
    }
    if (powerMode != PowerMode::Awake) {
        waitDuringRest();
        return;
    }
    updateBattery(now);
    runDemo(now);
    updateGame(now);
    if (dirty) {
        presentScreen();
        printState();
        dirty = false;
    }
    animate(now);
    delay(2);
}


