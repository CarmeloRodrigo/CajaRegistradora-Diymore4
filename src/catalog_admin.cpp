#include "catalog_admin.h"
#include <WebServer.h>
#include <WiFi.h>
#include <SD.h>
#include <cstddef>
#include "product_icons.h"
#include "catalog_media.h"
#include <esp_random.h>
#include <mbedtls/base64.h>
#include <cstring>

namespace {
WebServer server(80);
constexpr size_t PhotoBytes = IconSize * IconSize * sizeof(uint16_t);
constexpr char MediaKeyHeader[] = "X-Catalog-Key";
constexpr size_t MediaChunkBytes = 4608;
static uint8_t mediaBuffer[MediaChunkBytes];
constexpr const char *LanguageCodes[] = {"es", "ca", "en"};
constexpr const char *LanguageLabels[] = {"Espa&ntilde;ol", "Catal&agrave;", "English"};
struct MediaUpload {
    const char *dir, *path;
    File file;
    size_t written = 0, total = 0;
    bool started = false, ready = false;

    void clear() {
        if (file) file.close();
        if (started) SD.remove(path);
        started = ready = false;
        written = total = 0;
    }
};
MediaUpload photoUpload{"/caja-img", "/caja-img/upload.tmp"};
MediaUpload soundUploads[] = {
    {"/caja-snd", "/caja-snd/es.tmp"}, {"/caja-snd", "/caja-snd/ca.tmp"}, {"/caja-snd", "/caja-snd/en.tmp"}
};

void photoPath(uint32_t image, char (&path)[32]) {
    snprintf(path, sizeof(path), "/caja-img/%08lx.rgb", static_cast<unsigned long>(image));
}

void clearUploads() {
    photoUpload.clear();
    for (auto &upload : soundUploads) upload.clear();
}

void removeSound(uint32_t id) {
    if (!id) return;
    char path[32];
    catalogSoundPath(id, path);
    SD.remove(path);
}

class CatalogPage {
public:
    void operator+=(const char *text) { append(text, strlen(text)); }
    void operator+=(const String &text) { append(text.c_str(), text.length()); }
    void operator+=(const __FlashStringHelper *text) { *this += reinterpret_cast<const char *>(text); }

    void begin() {
        server.setContentLength(length);
        server.send(200, "text/html; charset=utf-8", "");
        client = server.client();
        transmitting = true;
    }

    bool flush() {
        if (healthy && used) healthy = client.write(buffer, used) == used;
        used = 0;
        return healthy;
    }

private:
    NetworkClient client;
    size_t length = 0, used = 0;
    uint8_t buffer[1024];
    bool transmitting = false, healthy = true;

    void append(const char *text, size_t count) {
        if (!transmitting) {
            length += count;
            return;
        }
        while (count && healthy) {
            size_t bytes = min(count, sizeof(buffer) - used);
            memcpy(buffer + used, text, bytes);
            used += bytes;
            text += bytes;
            count -= bytes;
            if (used == sizeof(buffer)) flush();
        }
    }
};

void appendImageFields(CatalogPage &html, bool editing) {
    html += F("<details><summary>Imagen</summary><label>Dibujo<select name='image'>");
    if (editing) html += F("<option value='keep'>Conservar imagen</option>");
    html += F("<option value='0'>Original del producto</option><option value='1'>Mascota</option>");
    for (const Product &product : Products) {
        html += String("<option value='") + product.track + "'>" + product.name + "</option>";
    }
    html += F("</select></label><label>Foto propia<input type='file' accept='image/jpeg,image/png'></label>"
        "<div class='crop' hidden><canvas width='144' height='144' aria-label='Vista previa'></canvas>"
        "<label>Zoom<input class='zoom' type='range' min='1' max='3' step='0.05' value='1'></label>"
        "<label>Horizontal<input class='pan-x' type='range' min='0' max='1' step='0.02' value='0.5'></label>"
        "<label>Vertical<input class='pan-y' type='range' min='0' max='1' step='0.02' value='0.5'></label></div>"
        "<p class='photo-status' role='status'></p></details>");
}
const char *categories[] = {"Fruta y zumo", "Panaderia", "Lacteos", "Despensa"};

bool number(const String &value, unsigned limit, unsigned &result) {
    if (value.isEmpty() || value.length() > 5) return false;
    result = 0;
    for (char c : value) {
        if (c < '0' || c > '9') return false;
        result = result * 10 + c - '0';
    }
    return result <= limit;
}

bool validName(const String &name) {
    if (name.isEmpty() || name.length() >= sizeof(Product::name)) return false;
    bool latin = false;
    for (unsigned char c : name) {
        if (latin) {
            if (c < 0x80 || c > 0xbf) return false;
            latin = false;
        } else if (c == 0xc3 || c == 0xc2) {
            latin = true;
        } else if (c < 32 || c >= 127) {
            return false;
        }
    }
    return !latin;
}

String escaped(const char *text) {
    String value;
    for (; *text; ++text) {
        switch (*text) {
            case '&': value += "&amp;"; break;
            case '<': value += "&lt;"; break;
            case '>': value += "&gt;"; break;
            case '"': value += "&quot;"; break;
            case '\'': value += "&#39;"; break;
            default: value += *text; break;
        }
    }
    return value;
}
}

void CatalogAdmin::load(Preferences *prefs) {
    storage = prefs;
    const size_t length = storage && storage->isKey("catalog") ? storage->getBytesLength("catalog") : 0;
    if (length == sizeof(data) || length == offsetof(CatalogData, sounds) ||
        length == offsetof(CatalogData, images)) {
        CatalogData stored;
        if (storage->getBytes("catalog", &stored, length) == length &&
            stored.version == data.version && stored.count >= BuiltinCount && stored.count <= CatalogCapacity) {
            bool valid = true;
            for (size_t i = 0; i < stored.count; ++i) {
                const auto &p = stored.items[i];
                bool namesValid = true;
                for (const auto &name : stored.names[i]) {
                    if (!memchr(name, 0, sizeof(name)) || (*name && !validName(name))) namesValid = false;
                }
                if (!namesValid || !memchr(p.name, 0, sizeof(p.name)) || !validName(p.name) || p.category > 3 ||
                    p.cents % 100 || p.cents > 9999900 ||
                    p.track != (i < BuiltinCount ? Products[i].track : 0)) {
                    valid = false;
                    break;
                }
            }
            if (valid) {
                data = stored;
                return;
            }
        }
    }
    memcpy(data.items, Products, sizeof(Products));
}

const Product *CatalogAdmin::nextProduct(uint8_t category, uint8_t &cursor) const {
    const Product *first = nullptr;
    uint8_t count = 0;
    for (size_t i = 0; i < data.count; ++i) {
        const size_t added = data.count - BuiltinCount;
        const size_t index = i < added ? data.count - 1 - i : i - added;
        const auto &p = data.items[index];
        if (p.category != category) continue;
        if (!first) first = &p;
        if (count++ == cursor) {
            ++cursor;
            return &p;
        }
    }
    cursor = first ? 1 : 0;
    return first;
}

size_t CatalogAdmin::countInCategory(uint8_t category) const {
    size_t count = 0;
    for (size_t i = 0; i < data.count; ++i) {
        if (data.items[i].category == category) ++count;
    }
    return count;
}

uint32_t CatalogAdmin::imageFor(const Product &product) const {
    for (size_t i = 0; i < data.count; ++i) {
        if (&data.items[i] != &product) continue;
        uint32_t image = data.images[i];
        return image == 0 ? product.track : image == 1 ? 0 : image;
    }
    return product.track;
}

uint32_t CatalogAdmin::soundFor(const Product &product, uint8_t language) const {
    for (size_t i = BuiltinCount; i < data.count; ++i) {
        if (&data.items[i] == &product && language < 3) return data.sounds[i][language];
    }
    return 0;
}

const char *CatalogAdmin::nameFor(const Product &product, uint8_t language) const {
    if (language > 0 && language < 3) {
        for (size_t i = BuiltinCount; i < data.count; ++i) {
            if (&data.items[i] == &product && data.names[i][language - 1][0]) return data.names[i][language - 1];
        }
    }
    return product.name;
}

bool CatalogAdmin::takeDeletion() {
    const bool changed = deleted;
    deleted = false;
    return changed;
}

fs::File CatalogAdmin::openPhoto(uint32_t image) {
    if (!isPhoto(image) || SD.cardType() == CARD_NONE) return {};
    char path[32];
    photoPath(image, path);
    File file = SD.open(path, FILE_READ);
    if (!file || file.size() != PhotoBytes) return {};
    return file;
}

bool CatalogAdmin::start() {
    if (running) return true;
    if (!revision) revision = esp_random() | 1u;
    if (!pass[0]) {
        unsigned digits = 0;
        String saved = storage && storage->isKey("web_pass") ? storage->getString("web_pass") : String();
        if (saved.length() == 8 && number(saved.substring(0, 4), 9999, digits) &&
            number(saved.substring(4), 9999, digits)) {
            saved.toCharArray(pass, sizeof(pass));
        } else {
            snprintf(pass, sizeof(pass), "%08lu", static_cast<unsigned long>(esp_random() % 100000000));
            if (storage) storage->putString("web_pass", pass);
        }
    }
    if (!requestToken[0]) {
        const String saved = storage && storage->isKey("web_token") ? storage->getString("web_token") : String();
        if (saved.length() == 16 && strspn(saved.c_str(), "0123456789abcdef") == 16) {
            saved.toCharArray(requestToken, sizeof(requestToken));
        } else {
            snprintf(requestToken, sizeof(requestToken), "%08lx%08lx",
                     static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()));
            if (storage) storage->putString("web_token", requestToken);
        }
    }
    static bool events = false;
    if (!events) {
        WiFi.onEvent([](arduino_event_id_t event, arduino_event_info_t info) {
            if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) {
                Serial.println("Catalogo Wi-Fi: dispositivo conectado");
            } else if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) {
                Serial.printf("Catalogo Wi-Fi: dispositivo desconectado, motivo=%u\n",
                              static_cast<unsigned>(info.wifi_ap_stadisconnected.reason));
            }
        });
        events = true;
    }
    WiFi.persistent(false);
    if (!WiFi.softAP(Network, pass, 1, false, 1)) {
        WiFi.mode(WIFI_OFF);
        return false;
    }
    static bool routes = false;
    if (!routes) {
        server.on("/", HTTP_GET, [this] { if (authorized()) page(); });
        server.on("/save", HTTP_POST, [this] { if (authorized()) save(); });
        static const char *headers[] = {MediaKeyHeader};
        server.collectHeaders(headers, sizeof(headers) / sizeof(headers[0]));
        server.on("/photo", HTTP_POST, [this] { if (authorized()) receiveMedia(-1); });
        for (int language = 0; language < 3; ++language) {
            server.on(String("/sound/") + LanguageCodes[language], HTTP_POST,
                      [this, language] { if (authorized()) receiveMedia(language); });
        }
        server.on("/remove", HTTP_GET, [this] { if (authorized()) removeProduct(false); });
        server.on("/remove", HTTP_POST, [this] { if (authorized()) removeProduct(true); });
        server.on("/finish", HTTP_POST, [this] { if (authorized()) finish(); });
        server.on("/network", HTTP_GET, [this] { if (authorized()) networkPage(); });
        server.on("/network", HTTP_POST, [this] { if (authorized()) configureNetwork(); });
        server.on("/prepare", HTTP_POST, [this] { if (authorized()) mediaSession(true); });
        server.on("/cancel", HTTP_POST, [this] { if (authorized()) mediaSession(false); });
        server.on("/alive", HTTP_POST, [this] {
            if (!authorized()) return;
            if (server.arg("token") != requestToken) {
                server.send(403, "text/plain", "Abre de nuevo el catalogo.");
                return;
            }
            lastRequest = millis();
            server.send(204);
        });
        routes = true;
    }
    server.begin();
    running = true;
    closeAt = 0;
    saveUntil = 0;
    lastRequest = millis();
    networkState = NetworkState::Setup;
    networkMessage = nullptr;
    network = {};
    if (storage && storage->isKey("wifi_home")) {
        NetworkCredentials saved;
        if (storage->getBytes("wifi_home", &saved, sizeof(saved)) == sizeof(saved) &&
            memchr(saved.ssid, 0, sizeof(saved.ssid)) && memchr(saved.password, 0, sizeof(saved.password))) {
            network = saved;
        }
    }
    snprintf(webAddress, sizeof(webAddress), "http://%s", WiFi.softAPIP().toString().c_str());
    if (network.ssid[0]) beginConnection(false);
    Serial.printf("Catalogo web: %s http://%s\n", Network, WiFi.softAPIP().toString().c_str());
    return true;
}

void CatalogAdmin::stop() {
    if (!running) return;
    endMediaSession();
    server.stop();
    WiFi.mode(WIFI_OFF);
    WiFi.scanDelete();
    running = false;
    networkState = NetworkState::Setup;
    networkChanged = false;
    scanRequested = false;
}

bool CatalogAdmin::poll() {
    if (!running) return false;
    server.handleClient();
    const uint32_t now = millis();
    if (saving()) {
        if (static_cast<int32_t>(now - saveUntil) < 0) {
            lastRequest = now;
            return false;
        }
        Serial.println("Catalogo HTTP: tiempo de guardado agotado");
        endMediaSession();
    }
    if (!closeAt) {
        updateNetwork(now);
        if (connecting() || (!homeConnected() && WiFi.softAPgetStationNum() != 0)) lastRequest = now;
    }
    const uint32_t idleLimit = homeConnected() ? 900000 : 300000;
    if ((!closeAt || static_cast<int32_t>(now - closeAt) < 0) && now - lastRequest < idleLimit) return false;
    Serial.println(closeAt ? "Catalogo Wi-Fi: cierre solicitado" : "Catalogo Wi-Fi: cierre por inactividad");
    stop();
    return true;
}

bool CatalogAdmin::takeNetworkChange() {
    const bool changed = networkChanged;
    networkChanged = false;
    return changed;
}

bool CatalogAdmin::authorized(bool challenge) {
    if (!homeConnected() && WiFi.status() != WL_CONNECTED) return true;
    if (server.authenticate("caja", pass)) return true;
    if (challenge) server.requestAuthentication(BASIC_AUTH, "Caja registradora");
    return false;
}

void CatalogAdmin::beginConnection(bool save) {
    networkState = NetworkState::Connecting;
    networkChanged = true;
    saveNetwork = save;
    connectAt = millis() + 700;
    connectionStarted = false;
    disconnectedAt = 0;
}

void CatalogAdmin::updateNetwork(uint32_t now) {
    if (connecting()) {
        if (!connectionStarted) {
            if (static_cast<int32_t>(now - connectAt) < 0) return;
            WiFi.scanDelete();
            scanRequested = false;
            WiFi.mode(WIFI_AP_STA);
            WiFi.softAP(Network, pass, 1, false, 1);
            WiFi.disconnect(false, false);
            WiFi.begin(network.ssid, network.password[0] ? network.password : nullptr);
            connectStarted = now;
            connectionStarted = true;
        }
        if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
            if (saveNetwork && (!storage || storage->putBytes("wifi_home", &network, sizeof(network)) != sizeof(network))) {
                networkMessage = "La red funciona, pero no se pudo guardar para la pr&oacute;xima vez.";
            } else {
                networkMessage = nullptr;
            }
            WiFi.mode(WIFI_STA);
            networkState = NetworkState::Home;
            snprintf(webAddress, sizeof(webAddress), "http://%s", WiFi.localIP().toString().c_str());
            Serial.printf("Catalogo Wi-Fi: red local %s\n", webAddress);
            networkChanged = true;
        } else if (now - connectStarted >= 18000) {
            WiFi.mode(WIFI_AP);
            networkState = NetworkState::Setup;
            networkMessage = "No se pudo conectar. Comprueba la clave y que la red tenga banda de 2,4 GHz.";
            snprintf(webAddress, sizeof(webAddress), "http://%s", WiFi.softAPIP().toString().c_str());
            networkChanged = true;
        }
    } else if (homeConnected()) {
        if (WiFi.status() == WL_CONNECTED) {
            disconnectedAt = 0;
        } else if (!disconnectedAt) {
            disconnectedAt = now;
        } else if (now - disconnectedAt >= 12000 && WiFi.softAP(Network, pass, 1, false, 1)) {
            WiFi.mode(WIFI_AP);
            networkState = NetworkState::Setup;
            networkMessage = "Se perdi&oacute; la red local. Puedes conectarte a la red de la caja.";
            snprintf(webAddress, sizeof(webAddress), "http://%s", WiFi.softAPIP().toString().c_str());
            networkChanged = true;
        }
    }
}

void CatalogAdmin::scanNetworks() {
    if (!running || connecting() || WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
    WiFi.scanDelete();
    if (!homeConnected()) WiFi.mode(WIFI_AP_STA);
    scanRequested = true;
    lastRequest = millis();
    WiFi.scanNetworks(true);
}

int16_t CatalogAdmin::scanResult() const {
    return scanRequested ? WiFi.scanComplete() : WIFI_SCAN_FAILED;
}

String CatalogAdmin::scannedName(uint8_t index) const {
    return WiFi.SSID(index);
}

bool CatalogAdmin::connectToNetwork(const String &ssid, const String &key) {
    if (!running || connecting() || ssid.isEmpty() || ssid.length() >= sizeof(network.ssid) ||
        key.length() >= sizeof(network.password) || (key.length() && key.length() < 8)) return false;
    ssid.toCharArray(network.ssid, sizeof(network.ssid));
    key.toCharArray(network.password, sizeof(network.password));
    networkMessage = nullptr;
    lastRequest = millis();
    beginConnection(true);
    return true;
}

void CatalogAdmin::configureNetwork() {
    lastRequest = millis();
    if (server.arg("token") != requestToken || connecting()) {
        server.send(409, "text/html; charset=utf-8", "<p>Vuelve a abrir la configuraci&oacute;n Wi-Fi.</p><a href='/network'>Volver</a>");
        return;
    }
    String ssid = server.arg("manual");
    if (ssid.isEmpty()) ssid = server.arg("ssid");
    const String key = server.arg("wifiPassword");
    if (!connectToNetwork(ssid, key)) {
        server.send(400, "text/html; charset=utf-8", "<p>Comprueba el nombre de red y la clave.</p><a href='/network'>Volver</a>");
        return;
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html; charset=utf-8",
                "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width'>"
                "<h1>Conectando la caja</h1><p>Vuelve a tu red habitual. La pantalla de la caja mostrar&aacute; la nueva direcci&oacute;n.</p>"
                "<p>Si la conexi&oacute;n falla, vuelve a la red CajaRegistradora y <a href='/network'>abre la configuraci&oacute;n</a>.</p>");
}

void CatalogAdmin::networkPage() {
    lastRequest = millis();
    if (server.hasArg("scan")) scanNetworks();
    const int16_t found = scanResult();
    const auto render = [&](CatalogPage &html) {
        html += F("<!doctype html><html lang='es'><meta charset='utf-8'><meta name='viewport' content='width=device-width'>"
            "<title>Wi-Fi de la caja</title><style>body{margin:2rem auto;padding:0 1rem;max-width:36rem;color:#233c31;background:#f8f3e7;font:16px system-ui}"
            "label{display:grid;margin:1rem 0}input,select,button{font:inherit;padding:.6rem}</style>"
            "<a href='/'>Volver al cat&aacute;logo</a><h1>Conectar a tu Wi-Fi</h1>");
        if (networkMessage) html += String("<p role='status'>") + networkMessage + "</p>";
        if (connecting()) {
            html += F("<p>La caja est&aacute; intentando conectar. Mira su pantalla.</p>");
            return;
        }
        if (found == WIFI_SCAN_RUNNING) {
            html += F("<meta http-equiv='refresh' content='2;url=/network'><p>Buscando redes de 2,4 GHz...</p>");
            return;
        }
        html += F("<p><a href='/network?scan=1'>Buscar redes</a></p>");
        html += String("<form method='post' action='/network'><input type='hidden' name='token' value='") +
            requestToken + "'><label>Red detectada<select name='ssid'><option value=''>Selecciona una red</option>";
        for (int16_t i = 0; i < found && i < 24; ++i) {
            const String ssid = WiFi.SSID(i);
            if (ssid.isEmpty()) continue;
            const String name = escaped(ssid.c_str());
            html += "<option value='" + name + "'>" + name + "</option>";
        }
        html += F("</select></label><label>Nombre de red manual (si no aparece)<input name='manual' maxlength='32'></label>"
            "<label>Clave de tu Wi-Fi<input name='wifiPassword' type='password' maxlength='64'></label>"
            "<button>Conectar</button></form></html>");
    };
    server.sendHeader("Cache-Control", "no-store");
    CatalogPage html;
    render(html);
    html.begin();
    render(html);
    html.flush();
}

void CatalogAdmin::endMediaSession() {
    clearUploads();
    if (saving()) networkChanged = true;
    saveUntil = 0;
}

void CatalogAdmin::mediaSession(bool begin) {
    if (server.arg("token") != requestToken) {
        server.send(403, "text/plain", "Abre de nuevo el catalogo.");
        return;
    }
    lastRequest = millis();
    if (begin) {
        if (closeAt || saving()) {
            server.send(409, "text/plain", "Ya hay una operacion en curso.");
            return;
        }
        clearUploads();
        saveUntil = lastRequest + 180000;
        networkChanged = true;
        Serial.println("Catalogo HTTP: guardado de archivos iniciado");
    } else {
        endMediaSession();
    }
    server.send(204);
}

void CatalogAdmin::finish() {
    if (saving()) {
        server.send(409, "text/html; charset=utf-8", "<p>Espera a que termine el guardado.</p><a href='/'>Volver</a>");
        return;
    }
    if (server.arg("key") != requestToken && server.arg("token") != requestToken) {
        Serial.printf("Catalogo HTTP: formulario caducado o sin clave (campos=%d)\n", server.args());
        server.send(403, "text/html; charset=utf-8",
                    "<p>Esta p&aacute;gina pertenece a una sesi&oacute;n anterior.</p>"
                    "<a href='/'>Abrir el cat&aacute;logo actualizado</a>");
        return;
    }
    server.send(200, "text/html; charset=utf-8",
                "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width'>"
                "<title>Cat&aacute;logo cerrado</title><h1>Ya puedes volver a jugar</h1>"
                "<p>La caja cerrar&aacute; su red Wi-Fi en unos segundos.</p>");
    closeAt = millis() + 1800;
}

void CatalogAdmin::page() {
    lastRequest = millis();
    unsigned id = 0;
    const bool editing = server.hasArg("id");
    if (editing && !number(server.arg("id"), data.count - 1, id)) {
        server.send(404, "text/plain", "Producto no encontrado.");
        return;
    }
    Serial.printf("Catalogo HTTP: pagina, heap=%lu\n", static_cast<unsigned long>(ESP.getFreeHeap()));
    server.sendHeader("Cache-Control", "no-store");
    CatalogPage html;
    const auto render = [&] {
        auto languageFields = [&](size_t index) {
            const bool exists = index < data.count;
            html += exists ? "<details><summary>Nombres y sonidos por idioma</summary>" : "<details open><summary>Nombres y sonidos por idioma</summary>";
            for (size_t language = 0; language < 3; ++language) {
                const char *name = exists ? (language == 0 ? data.items[index].name : data.names[index][language-1]) : "";
                html += String("<label>Nombre en ") + LanguageLabels[language] + "<input name='name" +
                        LanguageCodes[language] + "' maxlength='24' value='" + escaped(name) +
                        (language == 0 ? "' required></label>" : "'></label>");
                html += String("<label>Audio en ") + LanguageLabels[language] + " (MP3 o WAV, hasta 3 s)" +
                        (exists && data.sounds[index][language] ? " &middot; guardado" : "") +
                        "<input data-sound='" + LanguageCodes[language] + "' type='file' accept='.mp3,.wav,audio/mpeg,audio/wav'></label>";
            }
            html += "</details>";
        };
        html += F(R"HTML(<!doctype html><html lang="es"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Productos de la caja</title>
<meta name="referrer" content="no-referrer">
<style>
*{box-sizing:border-box}body{margin:0;background:#f8f3e7;color:#233c31;font:16px system-ui}
main{width:min(100% - 2rem,630px);margin:2rem auto 4rem}h1{font-size:2rem;line-height:1.1}h2{font-size:1.15rem;margin:1.7rem 0 .6rem}
form{display:flex;align-items:end;gap:.55rem;flex-wrap:wrap;background:white;border:1px solid #dcded1;border-radius:12px;padding:.7rem;margin:.45rem 0}
label{display:grid;gap:.25rem;font-size:.88rem}strong{flex:1;align-self:center;min-width:8rem}
input,select,button{font:inherit;border:1px solid #819487;border-radius:8px;padding:.6rem}input[type=number]{width:7rem}
button{color:white;background:#315c45;border-color:#315c45;font-weight:650}button:focus-visible,input:focus-visible,select:focus-visible{outline:3px solid #b76724;outline-offset:2px}
details{flex-basis:100%}details label{margin:.65rem 0}summary{cursor:pointer;font-weight:650}
canvas{display:block;width:144px;height:144px;border-radius:8px}.photo-status:empty{display:none}ul{padding:0;list-style:none}li a{display:flex;justify-content:space-between;padding:.75rem;color:#315c45;background:white;margin:.25rem 0;border-radius:8px}
input[type=file]{max-width:100%}
</style><main><h1>Productos de la caja</h1>)HTML");
        html += F("<p><a href='/network'>Configurar Wi-Fi</a></p>");
        if (server.hasArg("ok")) html += F("<p role='status'>Cambios guardados.</p>");
        String token = String("<input type='hidden' name='token' value='") + requestToken +
            "'><input type='hidden' name='rev' value='" + String(revision) + "'>";
        const String saveAction = String(" action='/save?key=") + requestToken + "'>";
        const String finishAction = String(" action='/finish?key=") + requestToken + "'>";
        html += "<form method='post'" + finishAction + token +
                           "<button>Volver a la caja</button></form>";
        if (editing) {
            const Product &p = data.items[id];
            html += "<p><a href='/'>Volver al cat&aacute;logo</a></p><h2>" + escaped(p.name) +
                "</h2><form method='post'" + saveAction + token +
                "<input type='hidden' name='id' value='" + String(id) +
                "'><label>Precio (&euro;)<input type='number' name='price' min='0' max='99999' inputmode='numeric' required value='" +
                String(p.cents / 100) + "'></label>";
            if (id >= BuiltinCount) languageFields(id);
            appendImageFields(html, true);
            html += F("<button>Guardar</button></form>");
            if (id >= BuiltinCount) {
                html += "<p><a href='/remove?id=" + String(id) + "&amp;rev=" + String(revision) +
                        "'>Eliminar producto</a></p>";
            }
        } else {
            if (data.count < CatalogCapacity) {
                html += "<h2>A&ntilde;adir producto</h2><form method='post'" + saveAction + token +
                    "<label>Categor&iacute;a<select name='category'><option value='0'>Fruta y zumo</option>"
                    "<option value='1'>Panader&iacute;a</option><option value='2'>L&aacute;cteos</option>"
                    "<option value='3'>Despensa</option></select></label>"
                    "<label>Precio (&euro;)<input type='number' name='price' min='0' max='99999' inputmode='numeric' required></label>";
                languageFields(data.count);
                appendImageFields(html, false);
                html += F("<button>A&ntilde;adir</button></form>");
            } else {
                html += F("<p>Cat&aacute;logo lleno. Puedes seguir editando precios.</p>");
            }
            for (size_t cat = 0; cat < 4; ++cat) {
                html += String("<h2>") + categories[cat] + "</h2><ul>";
                const size_t added = data.count - BuiltinCount;
                for (size_t i = 0; i < data.count; ++i) {
                    const size_t index = i < added ? data.count - 1 - i : i - added;
                    const Product &p = data.items[index];
                    if (p.category != cat) continue;
                    html += "<li><a href='/?id=" + String(index) + "'><span>" + escaped(p.name) +
                             "</span><span>" + String(p.cents / 100) + " &euro;</span></a></li>";
                }
                html += "</ul>";
            }
        }
        html += F(R"HTML(</main><script>
for (const form of document.forms) {
  const file = form.querySelector('input[type=file]:not([data-sound])');
  if (!file) continue;
  const soundInputs = Array.from(form.querySelectorAll('[data-sound]'));
  const crop = form.querySelector('.crop');
  const canvas = crop.querySelector('canvas');
  const controls = Array.from(crop.querySelectorAll('input'));
  const message = form.querySelector('.photo-status');
  const button = form.querySelector('button');
  const ctx = canvas.getContext('2d', {willReadFrequently:true});
  let image;
  let reading = false;
  let saving = false;
  let lastEdit = Date.now();
  function noteEdit() { lastEdit = Date.now(); }
  form.addEventListener('input',noteEdit);
  form.addEventListener('change',noteEdit);
  form.addEventListener('focusin',noteEdit);
  setInterval(() => {
    if (saving || document.hidden || Date.now()-lastEdit > 5*60*1000) return;
    const token = encodeURIComponent(form.elements.token.value);
    fetch('/alive?token='+token,{method:'POST',cache:'no-store'}).catch(() => {});
  },30000);
  const status = document.createElement('p');
  status.setAttribute('role','status');
  form.append(status);
  function preview() {
    if (!image) return;
    const [zoom,x,y] = controls.map(control => Number(control.value));
    const side = Math.min(image.naturalWidth,image.naturalHeight)/zoom;
    ctx.fillStyle = '#ffefcd';
    ctx.fillRect(0,0,144,144);
    ctx.drawImage(image,(image.naturalWidth-side)*x,(image.naturalHeight-side)*y,
                  side,side,0,0,144,144);
  }
  file.addEventListener('change', () => {
    image = null;
    crop.hidden = true;
    message.textContent = '';
    const selected = file.files[0];
    if (!selected) return;
    reading = true;
    const next = new Image();
    const url = URL.createObjectURL(selected);
    next.onload = next.onerror = event => {
      URL.revokeObjectURL(url);
      if (file.files[0] !== selected) return;
      reading = false;
      if (event.type === 'error') {
        message.textContent = 'Elige una imagen JPG o PNG.';
        return;
      }
      image = next;
      crop.hidden = false;
      preview();
    };
    next.src = url;
  });
  for (const control of controls) control.addEventListener('input', preview);
  form.addEventListener('submit', async event => {
    const photoSelected = file.files.length > 0;
    const sounds = soundInputs.filter(input => input.files.length);
    if (!photoSelected && !sounds.length) {
      status.textContent = 'Guardando…';
      return;
    }
    event.preventDefault();
    if (photoSelected && (reading || !image)) return;
    button.disabled = true;
    const added = [];
    saving = true;
    const total = sounds.length + Number(photoSelected);
    const tokenQuery = '?token='+encodeURIComponent(form.elements.token.value);
    let reserved = false;
    let completed = 0;
    async function upload(path, bytes, field, description) {
      const fileBytes = new Uint8Array(bytes);
      const chunkSize = 4608;
      for (let offset=0;offset<fileBytes.length;) {
        const block = fileBytes.subarray(offset,offset+chunkSize);
        const options = {
          method:'POST',
          headers:{'X-Catalog-Key':form.elements.token.value,'Content-Type':'text/plain'},
          body:btoa(String.fromCharCode(...block))
        };
        status.textContent = 'Subiendo '+description+' ('+(completed+1)+'/'+total+') '+
          Math.round(100*offset/fileBytes.length)+'%';
        let response;
        for (let attempt=0;attempt<2;attempt++) {
          const controller = new AbortController();
          const timer = setTimeout(() => controller.abort(),12000);
          try {
            response = await fetch(path+"?offset="+offset+"&size="+fileBytes.length,{...options,signal:controller.signal});
            break;
          } catch (error) {
            if (attempt === 1) throw new Error('Se interrumpió la subida de '+description+
              '. Comprueba que la caja sigue en WEB y vuelve a guardar.');
            status.textContent = 'Reintentando '+description+'…';
          } finally { clearTimeout(timer); }
        }
        if (!response.ok) throw new Error(await response.text());
        offset += block.length;
      }
      completed++;
      const input = document.createElement('input');
      input.type = 'hidden';
      input.name = field;
      input.value = '1';
      form.append(input);
      added.push(input);
    }
    try {
      status.textContent = 'Preparando el guardado…';
      const prepared = await fetch('/prepare'+tokenQuery,{method:'POST'});
      if (!prepared.ok) throw new Error(await prepared.text());
      reserved = true;
      if (photoSelected) {
        status.textContent = 'Guardando foto…';
        const rgba = ctx.getImageData(0,0,144,144).data;
        const rgb = new DataView(new ArrayBuffer(144*144*2));
        for (let i=0;i<rgba.length;i+=4) {
          rgb.setUint16(i/2,((rgba[i]>>3)<<11)|((rgba[i+1]>>2)<<5)|(rgba[i+2]>>3),true);
        }
        await upload('/photo',rgb.buffer,'photo','la foto');
      }
      for (const input of sounds) {
        status.textContent = 'Preparando el audio…';
        const Offline = window.OfflineAudioContext || window.webkitOfflineAudioContext;
        if (!Offline) throw new Error('Este navegador no puede convertir audio.');
        const bytes = await input.files[0].arrayBuffer();
        let decoded;
        try {
          decoded = await new Offline(1,1,32000).decodeAudioData(bytes);
        } catch (error) {
          throw new Error('Elige un audio MP3 o WAV que se pueda reproducir.');
        }
        if (decoded.duration > 3) throw new Error('La grabación debe durar como máximo 3 segundos.');
        const offline = new Offline(1,Math.max(1,Math.round(decoded.duration*32000)),32000);
        const source = offline.createBufferSource();
        source.buffer = decoded;
        source.connect(offline.destination);
        source.start();
        const samples = (await offline.startRendering()).getChannelData(0);
        const pcm = Uint8Array.from(samples, sample => Math.min(255,Math.max(0,Math.round(sample*127+128))));
        const language = {es:'español',ca:'catalán',en:'inglés'}[input.dataset.sound];
        await upload('/sound/'+input.dataset.sound,pcm.buffer,'sound'+input.dataset.sound,'el audio en '+language);
      }
      status.textContent = 'Guardando producto…';
      HTMLFormElement.prototype.submit.call(form);
    } catch (error) {
      if (reserved) fetch('/cancel'+tokenQuery,{method:'POST'}).catch(() => {});
      for (const input of added) input.remove();
      status.textContent = error.message || 'No se pudo completar el envío.';
      noteEdit();
      saving = false;
      button.disabled = false;
    }
  });
}
</script></html>)HTML");
    };
    render(); // Measure the response without allocating it in RAM.
    html.begin();
    render();
    Serial.println(html.flush() ? "Catalogo HTTP: pagina enviada" : "Catalogo HTTP: envio incompleto");
}

void CatalogAdmin::receiveMedia(int language) {
    lastRequest = millis();
    if (!saving() || server.header(MediaKeyHeader) != requestToken) {
        server.send(403, "text/plain", "La sesion de guardado ha caducado. Recarga el catalogo.");
        return;
    }
    const bool photo = language < 0;
    MediaUpload &upload = photo ? photoUpload : soundUploads[language];
    const unsigned limit = photo ? PhotoBytes : CatalogSoundLimit;
    unsigned offset = 0, total = 0;
    if (!number(server.arg("size"), limit, total) || !total || (photo && total != PhotoBytes) ||
        !number(server.arg("offset"), total, offset)) {
        server.send(400, "text/plain", "El tamano del archivo no es valido. Recarga el catalogo.");
        return;
    }
    saveUntil = lastRequest + 180000;
    const String encoded = server.arg("plain");
    size_t bytes = 0;
    if (encoded.isEmpty() || encoded.length() > (MediaChunkBytes * 4 + 2) / 3 ||
        mbedtls_base64_decode(mediaBuffer, sizeof(mediaBuffer), &bytes,
                              reinterpret_cast<const unsigned char *>(encoded.c_str()), encoded.length()) != 0 ||
        !bytes || bytes > total - offset) {
        server.send(400, "text/plain", "El navegador envio un bloque incompleto. Vuelve a guardar.");
        return;
    }
    if (upload.started && upload.total == total && offset + bytes <= upload.written) {
        server.send(200, "text/plain", "Bloque recibido");
        return;
    }
    if (!upload.started && offset == 0) {
        if (SD.cardType() == CARD_NONE || (!SD.exists(upload.dir) && !SD.mkdir(upload.dir))) {
            Serial.println("Catalogo HTTP: no se pudo abrir la carpeta de medios");
            server.send(503, "text/plain", "La microSD no esta disponible para escribir.");
            return;
        }
        SD.remove(upload.path);
        upload.file = SD.open(upload.path, FILE_WRITE);
        if (!upload.file) {
            Serial.println("Catalogo HTTP: no se pudo abrir el archivo temporal");
            server.send(503, "text/plain", "No se pudo crear el archivo en la microSD.");
            return;
        }
        upload.total = total;
        upload.started = true;
    }
    if (!upload.file || upload.total != total || offset != upload.written) {
        Serial.printf("Catalogo HTTP: bloque fuera de orden, recibido=%u esperado=%u\n",
                      offset, static_cast<unsigned>(upload.written));
        server.send(409, "text/plain", "La subida perdio el orden. Vuelve a guardar el producto.");
        return;
    }
    if (upload.file.write(mediaBuffer, bytes) != bytes) {
        Serial.println("Catalogo HTTP: error al escribir en la microSD");
        upload.clear();
        server.send(503, "text/plain", "La microSD rechazo la escritura del archivo.");
        return;
    }
    upload.written += bytes;
    if (upload.written == upload.total) {
        upload.file.close();
        upload.ready = true;
        Serial.printf("Catalogo HTTP: %s recibido (%u bytes)\n",
                      photo ? "imagen" : LanguageCodes[language], static_cast<unsigned>(upload.written));
    }
    server.send(200, "text/plain", "Bloque recibido");
}

void CatalogAdmin::removeProduct(bool confirm) {
    lastRequest = millis();
    unsigned id = 0;
    if (server.arg("rev") != String(revision) ||
        !number(server.arg("id"), data.count - 1, id) || id < BuiltinCount) {
        server.send(409, "text/html; charset=utf-8", "<p>El cat&aacute;logo ha cambiado.</p><a href='/'>Volver</a>");
        return;
    }
    if (!confirm) {
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "text/html; charset=utf-8",
                    "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width'>"
                    "<h1>Eliminar " + escaped(data.items[id].name) + "</h1><p>Se borrar&aacute;n sus nombres, foto y audios.</p>"
                    "<form method='post' action='/remove'><input type='hidden' name='token' value='" + requestToken +
                    "'><input type='hidden' name='id' value='" + String(id) + "'><input type='hidden' name='rev' value='" +
                    String(revision) + "'><button>Confirmar eliminaci&oacute;n</button> <a href='/'>Cancelar</a></form>");
        return;
    }
    if (server.arg("token") != requestToken) {
        server.send(403, "text/plain", "Abre de nuevo el catalogo.");
        return;
    }
    const Product previous = data.items[id];
    const uint32_t image = data.images[id];
    uint32_t sounds[3];
    char names[2][sizeof(Product::name)];
    memcpy(sounds, data.sounds[id], sizeof(sounds));
    memcpy(names, data.names[id], sizeof(names));
    const size_t tail = data.count - id - 1;
    const size_t last = --data.count;
    memmove(data.items + id, data.items + id + 1, tail * sizeof(data.items[0]));
    memmove(data.images + id, data.images + id + 1, tail * sizeof(data.images[0]));
    memmove(data.sounds + id, data.sounds + id + 1, tail * sizeof(data.sounds[0]));
    memmove(data.names + id, data.names + id + 1, tail * sizeof(data.names[0]));
    data.items[last] = {};
    data.images[last] = 0;
    memset(data.sounds[last], 0, sizeof(data.sounds[last]));
    memset(data.names[last], 0, sizeof(data.names[last]));
    if (!storage || storage->putBytes("catalog", &data, sizeof(data)) != sizeof(data)) {
        memmove(data.items + id + 1, data.items + id, tail * sizeof(data.items[0]));
        memmove(data.images + id + 1, data.images + id, tail * sizeof(data.images[0]));
        memmove(data.sounds + id + 1, data.sounds + id, tail * sizeof(data.sounds[0]));
        memmove(data.names + id + 1, data.names + id, tail * sizeof(data.names[0]));
        data.items[id] = previous;
        data.images[id] = image;
        memcpy(data.sounds[id], sounds, sizeof(sounds));
        memcpy(data.names[id], names, sizeof(names));
        ++data.count;
        server.send(500, "text/plain", "No se pudo guardar el catalogo.");
        return;
    }
    if (isPhoto(image)) {
        char path[32];
        photoPath(image, path);
        SD.remove(path);
    }
    for (uint32_t sound : sounds) removeSound(sound);
    ++revision;
    deleted = true;
    Serial.println("Catalogo HTTP: producto eliminado");
    server.sendHeader("Location", "/?ok=1");
    server.send(303, "text/html; charset=utf-8", "<p>Producto eliminado.</p><a href='/'>Volver al cat&aacute;logo</a>");
}

void CatalogAdmin::save() {
    lastRequest = millis();
    Serial.println("Catalogo HTTP: POST recibido");
    unsigned euros, id = data.count, category = 0, icon = 0;
    const String selection = server.arg("image");
    const bool editing = server.hasArg("id");
    const bool withPhoto = server.arg("photo") == "1";
    if (server.arg("key") != requestToken && server.arg("token") != requestToken) {
        endMediaSession();
        Serial.printf("Catalogo HTTP: formulario caducado o sin clave (campos=%d)\n", server.args());
        server.send(403, "text/html; charset=utf-8",
                    "<p>Esta p&aacute;gina pertenece a una sesi&oacute;n anterior.</p>"
                    "<a href='/'>Abrir el cat&aacute;logo actualizado</a>");
        return;
    }
    if (server.arg("rev") != String(revision)) {
        endMediaSession();
        server.send(409, "text/html; charset=utf-8", "<p>El cat&aacute;logo ha cambiado.</p><a href='/'>Volver</a>");
        return;
    }
    const bool custom = !editing || (number(server.arg("id"), data.count - 1, id) && id >= BuiltinCount);
    String names[3];
    bool namesValid = true;
    bool withSound[3] = {};
    if (custom) {
        for (size_t i = 0; i < 3; ++i) {
            names[i] = server.arg(String("name") + LanguageCodes[i]);
            names[i].trim();
            if ((i == 0 || !names[i].isEmpty()) && !validName(names[i])) namesValid = false;
            withSound[i] = server.arg(String("sound") + LanguageCodes[i]) == "1";
            if (withSound[i] && !soundUploads[i].ready) namesValid = false;
        }
    }
    if ((!selection.isEmpty() && selection != "keep" &&
         (!number(selection, 34, icon) || (icon > 1 && !productIcon(icon)))) ||
        !number(server.arg("price"), 99999, euros) ||
        (editing && !number(server.arg("id"), data.count - 1, id)) ||
        !namesValid || (!editing && (id >= CatalogCapacity || !number(server.arg("category"), 3, category)))) {
        endMediaSession();
        server.send(400, "text/html; charset=utf-8",
                    "<p>Revisa el nombre, la categor&iacute;a y el precio entero.</p><a href='/'>Volver</a>");
        return;
    }
    if (withPhoto && !photoUpload.ready) {
        endMediaSession();
        server.send(400, "text/plain", "La foto no se pudo guardar. Comprueba la microSD.");
        return;
    }
    Serial.printf("Catalogo HTTP: guardando id=%u foto=%u heap=%lu\n", id, static_cast<unsigned>(withPhoto), static_cast<unsigned long>(ESP.getFreeHeap()));
    const uint32_t previous = data.images[id];
    uint32_t imageChoice = selection.isEmpty() || selection == "keep" ? previous : icon;
    char savedPath[32] = {};
    if (withPhoto) {
        const uint32_t image = esp_random() | 0x80000000u;
        photoPath(image, savedPath);
        if (SD.exists(savedPath) || !SD.rename(photoUpload.path, savedPath)) {
            endMediaSession();
            server.send(500, "text/plain", "No se pudo guardar la foto en la microSD.");
            return;
        }
        imageChoice = image;
    }
    uint32_t newSounds[3] = {};
    for (size_t i = 0; i < 3; ++i) {
        if (!withSound[i]) continue;
        const uint32_t sound = esp_random() | 0x80000000u;
        char path[32];
        catalogSoundPath(sound, path);
        if (SD.exists(path) || !SD.rename(soundUploads[i].path, path)) {
            for (uint32_t staged : newSounds) removeSound(staged);
            if (savedPath[0]) SD.remove(savedPath);
            endMediaSession();
            server.send(500, "text/plain", "No se pudo guardar uno de los audios.");
            return;
        }
        newSounds[i] = sound;
    }
    endMediaSession();
    Product &p = data.items[id];
    const Product original = p;
    uint32_t originalSounds[3];
    char originalNames[2][sizeof(Product::name)];
    memcpy(originalSounds, data.sounds[id], sizeof(originalSounds));
    memcpy(originalNames, data.names[id], sizeof(originalNames));
    if (!editing) {
        p.category = category;
        ++data.count;
    }
    if (custom) {
        names[0].toCharArray(p.name, sizeof(p.name));
        for (size_t i = 1; i < 3; ++i) names[i].toCharArray(data.names[id][i-1], sizeof(p.name));
    }
    for (size_t i = 0; i < 3; ++i) if (newSounds[i]) data.sounds[id][i] = newSounds[i];
    p.cents = euros * 100u;
    data.images[id] = imageChoice;
    if (!storage || storage->putBytes("catalog", &data, sizeof(data)) != sizeof(data)) {
        p = original;
        data.images[id] = previous;
        memcpy(data.sounds[id], originalSounds, sizeof(originalSounds));
        memcpy(data.names[id], originalNames, sizeof(originalNames));
        if (!editing) --data.count;
        if (savedPath[0]) SD.remove(savedPath);
        for (uint32_t staged : newSounds) removeSound(staged);
        server.send(500, "text/plain", "No se pudo guardar el catalogo.");
        return;
    }
    for (size_t i = 0; i < 3; ++i) if (newSounds[i]) removeSound(originalSounds[i]);
    if (isPhoto(previous) && previous != data.images[id]) {
        char oldPath[32];
        photoPath(previous, oldPath);
        SD.remove(oldPath);
    }
    Serial.println("Catalogo HTTP: guardado");
    server.sendHeader("Location", "/?ok=1");
    server.send(303, "text/html; charset=utf-8",
                "<p>Producto guardado.</p><a href='/?ok=1'>Volver al cat&aacute;logo</a>");
}
