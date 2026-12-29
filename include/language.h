#pragma once
#include <Arduino.h>

enum class Language : uint8_t { Spanish, Catalan, English };

enum class Text : uint8_t {
    Demo, Stop, Keys, Back, Games, Sale, VolumeShort, Volume, Return,
    Fruit, Bread, Dairy, Cereal, Total, Price, Paid, Hello, Thanks, ChooseItem, Items,
    FindMenu, NumbersMenu, PayMenu, FindPrompt, NumberPrompt, PayPrompt,
    Correct, Retry, Complete, FiveOfFive, Again, Menu,
    Setup, Exit, Screen, Sleep, LanguageName, Controls, SwipeMenu, SwipeSale, Basket, ManualItem, NoProducts, Restart, RestartPrompt, Cancel, Count
};

// ASCII display strings use the LCD's small built-in font consistently.
constexpr const char *Translations[][3] = {
    {"DEMO", "DEMO", "DEMO"},
    {"PARAR", "ATURA", "STOP"},
    {"TECLAS", "TECLES", "KEYS"},
    {"VOLVER", "TORNA", "BACK"},
    {"JUEGOS", "JOCS", "GAMES"},
    {"CAJA", "CAIXA", "TILL"},
    {"VOL", "VOL", "VOL"},
    {"Volumen", "Volum", "Volume"},
    {"ATRAS", "ENRERE", "BACK"},
    {"FRUTA", "FRUITA", "FRUIT"},
    {"PAN", "PA", "BREAD"},
    {"LACTEO", "LACTIC", "DAIRY"},
    {"CEREAL", "CEREAL", "CEREAL"},
    {"TOTAL", "TOTAL", "TOTAL"},
    {"PRECIO", "PREU", "PRICE"},
    {"COBRADO", "COBRAT", "PAID"},
    {"HOLA!", "HOLA!", "HELLO!"},
    {"GRACIAS!", "GRACIES!", "THANKS!"},
    {"Elige producto", "Tria producte", "Choose item"},
    {"productos", "productes", "items"},
    {"1 BUSCA PRODUCTO", "1 BUSCA PRODUCTE", "1 FIND THE FOOD"},
    {"2 NUMEROS", "2 NUMEROS", "2 FIND THE NUMBER"},
    {"3 PAGA CON MONEDAS", "3 PAGA AMB MONEDES", "3 PAY WITH COINS"},
    {"BUSCA SU TECLA", "BUSCA LA TECLA", "FIND ITS KEY"},
    {"TOCA EL NUMERO", "TOCA EL NUMERO", "TAP THE NUMBER"},
    {"PAGA %u EUR", "PAGA %u EUR", "PAY %u EUR"},
    {"MUY BIEN!", "MOLT BE!", "WELL DONE!"},
    {"OTRA VEZ!", "TORNA-HI!", "TRY AGAIN!"},
    {"GENIAL!", "GENIAL!", "GREAT!"},
    {"5 DE 5", "5 DE 5", "5 OF 5"},
    {"OTRA", "MES", "AGAIN"},
    {"MENU", "MENU", "MENU"},
    {"AJUSTES", "AJUSTOS", "SETUP"},
    {"SALIR", "SORTIR", "EXIT"},
    {"Pantalla", "Pantalla", "Screen"},
    {"Suspender", "Repos", "Sleep"},
    {"Idioma", "Idioma", "Language"},
    {"Opciones", "Opcions", "Options"},
    {"Desliza al menu", "Llisca al menu", "Swipe for menu"},
    {"Desliza a caja", "Llisca a caixa", "Swipe to till"},
    {"Ticket", "Tiquet", "Receipt"},
    {"Precio manual", "Preu manual", "Manual price"},
    {"Sin productos", "Sense productes", "No products"},
    {"REINICIAR", "REINICIA", "RESTART"},
    {"Reiniciar la caja?", "Reiniciar la caixa?", "Restart the till?"},
    {"CANCELAR", "CANCELLA", "CANCEL"},
};
static_assert(sizeof(Translations) / sizeof(Translations[0]) == static_cast<size_t>(Text::Count),
              "Every interface text needs three translations");

constexpr const char *ProductTranslations[][3] = {
    {"Manzana", "Poma", "Apple"},
    {"Platano", "Platan", "Banana"},
    {"Fresa", "Maduixa", "Strawberry"},
    {"Pan", "Pa", "Bread"},
    {"Croissant", "Croissant", "Croissant"},
    {"Galletas", "Galetes", "Cookies"},
    {"Leche", "Llet", "Milk"},
    {"Queso", "Formatge", "Cheese"},
    {"Yogur", "Iogurt", "Yogurt"},
    {"Cereales", "Cereals", "Cereal"},
    {"Arroz", "Arros", "Rice"},
    {"Pasta", "Pasta", "Pasta"},
    {"Zumo", "Suc", "Juice"},
    {"Cafe", "Cafe", "Coffee"},
};

inline const char *translate(Text id, Language language) {
    return Translations[static_cast<uint8_t>(id)][static_cast<uint8_t>(language)];
}

inline const char *translatedProduct(uint16_t track, Language language) {
    constexpr size_t count = sizeof(ProductTranslations) / sizeof(ProductTranslations[0]);
    if (track < 21 || track - 21 >= count) return "";
    return ProductTranslations[track - 21][static_cast<uint8_t>(language)];
}
