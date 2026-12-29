#pragma once
#include <Preferences.h>
#include <FS.h>
#include "products.h"

class CatalogAdmin {
public:
    void load(Preferences *storage);
    const Product *nextProduct(uint8_t category, uint8_t &cursor) const;
    size_t countInCategory(uint8_t category) const;
    uint32_t imageFor(const Product &product) const;
    uint32_t soundFor(const Product &product, uint8_t language) const;
    const char *nameFor(const Product &product, uint8_t language) const;
    bool takeDeletion();
    static bool isPhoto(uint32_t image) { return image >= 256; }
    static fs::File openPhoto(uint32_t image);
    bool start();
    void stop();
    bool poll();
    bool active() const { return running; }
    bool saving() const { return saveUntil != 0; }
    bool homeConnected() const { return networkState == NetworkState::Home; }
    bool connecting() const { return networkState == NetworkState::Connecting; }
    bool takeNetworkChange();
    void scanNetworks();
    int16_t scanResult() const;
    String scannedName(uint8_t index) const;
    bool connectToNetwork(const String &ssid, const String &key);
    bool connectionFailed() const { return networkState == NetworkState::Setup && networkMessage; }
    const char *address() const { return webAddress; }
    const char *password() const { return pass; }
    static constexpr char Network[] = "CajaRegistradora";

private:
    enum class NetworkState { Setup, Connecting, Home };
    struct NetworkCredentials {
        char ssid[33] = {};
        char password[65] = {};
    };
    NetworkCredentials network;
    NetworkState networkState = NetworkState::Setup;
    uint32_t connectAt = 0, connectStarted = 0, disconnectedAt = 0;
    bool connectionStarted = false, saveNetwork = false, networkChanged = false, scanRequested = false;
    const char *networkMessage = nullptr;
    char webAddress[24] = "http://192.168.4.1";

    struct CatalogData {
        uint32_t version = 1;
        uint8_t count = BuiltinCount;
        Product items[CatalogCapacity] = {};
        uint32_t images[CatalogCapacity] = {}; // 0 = original, 1 = mascot, 21-34 = drawing, >=256 = photo.
        uint32_t sounds[CatalogCapacity][3] = {};
        char names[CatalogCapacity][2][sizeof(Product::name)] = {};
    };
    CatalogData data;
    Preferences *storage = nullptr;
    bool running = false;
    uint32_t lastRequest = 0, closeAt = 0, revision = 0, saveUntil = 0;
    bool deleted = false;
    char pass[9] = {};
    char requestToken[17] = {};
    void page();
    void save();
    void receiveMedia(int language);
    void removeProduct(bool confirm);
    void finish();
    void mediaSession(bool begin);
    void endMediaSession();
    bool authorized(bool challenge = true);
    void networkPage();
    void configureNetwork();
    void updateNetwork(uint32_t now);
    void beginConnection(bool save);
};
