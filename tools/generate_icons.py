"""Draw the grocery toy icons and convert them to the screen's RGB565 format."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter

BASE_SIZE = 96
SIZE = 144
SCALE = 4
BACKGROUND = "#FFEFCD"  # RGB565 0xFF79, the interface's background color.
PAPER = "#E8E2CD"
ROOT = Path(__file__).resolve().parents[1]


class Icon:
    def __init__(self):
        self.image = Image.new("RGB", (BASE_SIZE * SCALE, BASE_SIZE * SCALE), BACKGROUND)
        # A soft contact shadow and antialiasing add depth while keeping the toy palette.
        shadow = Image.new("RGBA", self.image.size, (0, 0, 0, 0))
        ImageDraw.Draw(shadow).ellipse(self.coordinates((15, 79, 84, 92)), fill=(99, 73, 42, 70))
        shadow = shadow.filter(ImageFilter.GaussianBlur(2.8 * SCALE))
        self.image = Image.alpha_composite(self.image.convert("RGBA"), shadow).convert("RGB")
        self.draw = ImageDraw.Draw(self.image)

    def coordinates(self, values):
        return tuple(round(value * SCALE) for value in values)

    def rect(self, box, color, radius=0):
        self.draw.rounded_rectangle(self.coordinates(box), radius * SCALE, fill=color)

    def ellipse(self, box, color):
        self.draw.ellipse(self.coordinates(box), fill=color)

    def polygon(self, points, color):
        self.draw.polygon([self.coordinates(point) for point in points], fill=color)

    def line(self, points, color, width=2):
        self.draw.line([self.coordinates(point) for point in points],
                       fill=color, width=width * SCALE, joint="curve")

    def arc(self, box, start, end, color, width=2):
        self.draw.arc(self.coordinates(box), start=start, end=end, fill=color,
                      width=width * SCALE)

    def finish(self):
        return self.image.resize((SIZE, SIZE), Image.Resampling.LANCZOS)


def apple(i):
    i.rect((46, 10, 52, 27), "#86543B", 3)
    i.polygon([(47, 21), (33, 17), (25, 9), (34, 8), (47, 15)], "#448658")
    i.line([(34, 13), (47, 20)], "#64A66B", 2)
    i.ellipse((17, 26, 58, 86), "#A52D32")
    i.ellipse((39, 25, 80, 85), "#A52D32")
    i.ellipse((23, 23, 57, 78), "#C73537")
    i.ellipse((43, 23, 76, 80), "#C73537")
    i.rect((33, 35, 65, 77), "#C73537", 13)
    i.ellipse((24, 30, 40, 60), "#DF5148")
    i.ellipse((25, 32, 36, 54), "#E96355")
    i.ellipse((28, 35, 34, 44), "#EF7163")
    i.arc((19, 30, 78, 84), 23, 132, "#942B31", 2)


def banana(i):
    i.polygon([(16, 23), (25, 28), (32, 45), (46, 60), (64, 62),
               (75, 52), (80, 37), (85, 40), (83, 60), (72, 76),
               (54, 82), (34, 74), (20, 54)], "#B88428")
    i.polygon([(15, 20), (24, 26), (31, 43), (46, 57), (64, 60),
               (75, 47), (80, 34), (84, 37), (80, 57), (70, 71),
               (52, 77), (34, 68), (20, 50)], "#E7BC4D")
    i.line([(24, 38), (31, 53), (45, 65), (63, 67)], "#F5D681", 4)
    i.rect((15, 18, 24, 30), "#65533E", 3)
    i.rect((79, 32, 85, 41), "#80633F", 3)


def strawberry(i):
    i.ellipse((23, 24, 73, 63), "#A63B39")
    i.polygon([(23, 39), (73, 39), (65, 60), (48, 82), (30, 60)], "#BF4543")
    i.ellipse((27, 24, 70, 56), "#CB4E48")
    i.polygon([(22, 30), (39, 24), (43, 14), (48, 23), (57, 12),
               (59, 24), (75, 29), (59, 37), (47, 30), (34, 37)], "#547D50")
    for x, y in [(33, 43), (48, 41), (62, 43), (39, 55), (57, 54), (48, 68)]:
        i.ellipse((x-2, y-2, x+2, y+1), "#F1C17A")


def toast(i):
    # The toy is a thick loaf with a darker wooden crust and a tan cut face.
    i.rect((13, 30, 68, 80), "#6F4A38", 10)
    i.ellipse((10, 21, 69, 58), "#76513D")
    i.polygon([(17, 29), (45, 18), (72, 28), (82, 42), (73, 73),
               (39, 83), (15, 76)], "#815941")
    i.ellipse((33, 31, 85, 64), "#8A5E46")
    i.rect((38, 45, 81, 85), "#8A5E46", 8)
    i.ellipse((38, 36, 80, 61), "#D7AE7C")
    i.rect((43, 48, 76, 80), "#D7AE7C", 6)
    i.arc((37, 35, 81, 62), 195, 325, "#E4C097", 2)
    i.line([(14, 53), (13, 65), (18, 74)], "#987059", 2)
    for x, y in [(49,55),(61,48),(70,62),(54,70),(64,74)]:
        i.ellipse((x,y,x+2,y+2),"#C49B6B")


def croissant(i):
    i.polygon([(15, 49), (23, 30), (36, 19), (61, 19), (74, 30),
               (82, 51), (75, 73), (66, 66), (64, 48), (48, 39),
               (32, 48), (30, 68), (19, 75)], "#A87131")
    i.polygon([(19, 47), (25, 32), (38, 22), (60, 22), (72, 32),
               (78, 48), (74, 68), (68, 61), (65, 45), (48, 35),
               (31, 45), (27, 66), (21, 67)], "#C79348")
    i.line([(34, 26), (39, 39)], "#E7B76B", 4)
    i.line([(49, 23), (49, 34)], "#E7B76B", 4)
    i.line([(64, 27), (59, 40)], "#E7B76B", 4)


def cookie(i):
    i.ellipse((14, 18, 82, 83), "#966137")
    i.ellipse((15, 14, 79, 77), "#CAA06B")
    i.arc((19, 18, 75, 73), 190, 310, "#E2B986", 3)
    for x, y in [(32, 32), (54, 26), (64, 43), (37, 53), (56, 61), (25, 45)]:
        i.ellipse((x-4, y-4, x+4, y+4), "#76513F")


def cow(i, x, y, color):
    # Generic cow pictogram on the toy milk carton's medallion.
    i.line([(x-7,y-7),(x-10,y-12),(x-10,y-5)], color, 2)
    i.line([(x+7,y-7),(x+10,y-12),(x+10,y-5)], color, 2)
    i.ellipse((x-12,y-9,x-5,y-3),color)
    i.ellipse((x+5,y-9,x+12,y-3),color)
    i.rect((x-8,y-8,x+8,y+7),color,6)
    i.ellipse((x-8,y+2,x+8,y+10),"#2D8CA8")
    i.ellipse((x-5,y+5,x-3,y+7),color)
    i.ellipse((x+3,y+5,x+5,y+7),color)
    i.ellipse((x-4,y-4,x-2,y-2),"#2D8CA8")
    i.ellipse((x+2,y-4,x+4,y-2),"#2D8CA8")


def orange_slice(i,x,y,color):
    i.ellipse((x-11,y-11,x+11,y+11),color)
    i.ellipse((x-9,y-9,x+9,y+9),"#E78247")
    for dx,dy in [(0,9),(0,-9),(9,0),(-9,0),(6,6),(-6,6),(6,-6),(-6,-6)]:
        i.line([(x,y),(x+dx,y+dy)],color,1)
    i.ellipse((x-2,y-2,x+2,y+2),color)


def carton(i, accent, dark, is_milk):
    i.polygon([(68, 17),(80, 29),(80, 86),(68, 90)],"#AFB0A3")
    i.polygon([(68, 68),(80, 65),(80, 86),(68, 90)],dark)
    i.rect((23, 13, 68, 23),dark,2)
    i.polygon([(23, 19),(68, 19),(71, 34),(21, 34)],"#D6D8CD")
    i.rect((20, 34, 71, 88),"#E9E7D9",3)
    i.rect((20, 70, 71, 88),accent,2)
    i.line([(22,35),(22,68)],"#F8F3DE",2)
    i.line([(67,35),(67,69)],"#C8C9B6",1)
    i.ellipse((33, 22, 53, 34),dark)
    i.ellipse((33, 19, 53, 30),accent)
    i.arc((35,20,50,28),190,320,"#DBD9B7",1)
    i.ellipse((29, 42, 63, 70),dark)
    i.ellipse((28, 39, 62, 67),accent)
    if is_milk:
        cow(i,45,52,PAPER)
    else:
        orange_slice(i,45,53,PAPER)


def milk(i):
    carton(i,"#1987A9","#195B78",True)


def juice(i):
    carton(i,"#E67F40","#AC4F2A",False)


def cheese(i):
    i.polygon([(17, 57),(65, 29),(80, 48),(80, 72),(29, 82),(17, 76)],"#AF7938")
    i.polygon([(17, 57),(65, 29),(80, 48),(29, 65)],"#E1B75B")
    i.polygon([(29, 65),(80, 48),(80, 72),(29, 82)],"#D4A249")
    i.ellipse((49, 46, 61, 53),"#AE7E39")
    i.ellipse((62, 58, 72, 65),"#AC7D39")
    i.ellipse((34, 69, 44, 75),"#AE7E39")


def yogurt(i):
    i.polygon([(23,34),(72,34),(65,79),(32,82)],"#D7D1C0")
    i.polygon([(63,35),(72,34),(65,79),(57,80)],"#C1B8A7")
    i.rect((20,28,75,38),"#B95F6A",4)
    i.ellipse((29,35,67,44),"#D9808B")
    i.ellipse((35,47,61,72),"#BB626C")
    i.ellipse((43,53,55,66),PAPER)


def box(i, base, side, top):
    i.polygon([(26,13),(72,11),(80,18),(80,82),(72,88),(26,88)],side)
    i.polygon([(26,13),(72,11),(80,18),(72,22)],top)
    i.rect((18,15,73,89),base,5)
    i.rect((18,17,23,87),side,4)
    i.line([(25,19),(66,19)],top,2)
    i.line([(70,24),(70,85)],top,1)


def cereals(i):
    box(i,"#E2A62F","#B47723","#F1C466")
    i.ellipse((26,22,65,58),PAPER)
    i.ellipse((34,42,58,51),"#C88E28")
    i.polygon([(33,41),(59,41),(55,53),(38,53)],"#D6A036")
    i.ellipse((37,55,55,57),"#D6A036")
    for x,y in [(37,34),(49,31),(54,36),(45,38)]:
        i.ellipse((x-2,y-4,x+2,y+2),"#D6A036")
    i.line([(34,68),(61,68)],PAPER,3)
    i.line([(45,76),(61,76)],PAPER,3)


def coffee(i):
    box(i,"#927268","#70534A","#AD8D81")
    i.ellipse((26,23,65,59),PAPER)
    i.ellipse((35,28,57,54),"#89685C")
    i.line([(39,51),(46,46),(47,39),(52,31)],PAPER,2)
    i.line([(34,68),(61,68)],PAPER,3)
    i.line([(45,76),(61,76)],PAPER,3)


def rice(i):
    box(i,"#8FA68A","#6D846A","#B5C4A5")
    i.ellipse((28,24,64,59),PAPER)
    for x,y in [(34,36),(42,34),(52,37),(37,44),(48,44),(54,48),(42,52)]:
        i.rect((x-3,y-1,x+3,y+1),"#A9A083",2)
    i.line([(33,68),(61,68)],PAPER,3)


def pasta(i):
    box(i,"#C37D4F","#98603B","#E3A881")
    i.rect((29,25,64,65),PAPER,5)
    for x in range(34,63,5):
        i.rect((x,30,x+2,60),"#D6A646",1)
    i.line([(33,73),(61,73)],PAPER,3)


def mascot(i):
    # The friendly green grocery character, with a round body, leaf and little feet.
    i.ellipse((18,70,42,88), "#406348")
    i.ellipse((54,70,78,88), "#406348")
    i.ellipse((7,39,26,57), "#82AA65")
    i.ellipse((70,39,89,57), "#82AA65")
    i.ellipse((16,21,80,81), "#628F50")
    i.ellipse((19,20,77,75), "#98BD77")
    i.ellipse((25,25,70,69), "#AACC85")
    i.rect((46,9,52,24), "#75513D", 3)
    i.polygon([(49,20),(55,7),(73,8),(67,19),(53,24)], "#49744A")
    i.line([(53,19),(65,11)], "#7DA56B", 2)
    for x in (29, 55):
        i.ellipse((x,33,x+15,51), "#FFF9E6")
        i.ellipse((x+5,37,x+13,48), "#294A36")
        i.ellipse((x+7,38,x+10,41), "#FFFFFF")
    for x in (27,65):
        i.ellipse((x-5,52,x+5,59), "#EDB281")
    i.arc((37,45,59,64),0,180,"#35583D",3)
    i.ellipse((44,57,51,61),"#E29F80")
    i.arc((21,23,71,68),190,285,"#CDE2AA",2)


PRODUCTS = [
    (0, "Mascota", mascot),
    (21, "Manzana", apple), (22, "Platano", banana), (23, "Fresa", strawberry),
    (24, "Pan", toast), (25, "Croissant", croissant), (26, "Galletas", cookie),
    (27, "Leche", milk), (28, "Queso", cheese), (29, "Yogur", yogurt),
    (30, "Cereales", cereals), (31, "Arroz", rice), (32, "Pasta", pasta),
    (33, "Zumo", juice), (34, "Cafe", coffee),
]


def rgb565(pixel):
    r,g,b = pixel
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def main():
    icons = []
    for track, name, draw in PRODUCTS:
        icon = Icon()
        draw(icon)
        icons.append((track, name, icon.finish()))

    source = ['// Generated by tools/generate_icons.py. Edit that script to change the artwork.',
              '#include <Arduino.h>', '#include "product_icons.h"', '']
    for track, name, image in icons:
        pixels = [rgb565(pixel) for pixel in image.getdata()]
        source.append(f'const uint16_t icon{track}[IconSize * IconSize] PROGMEM = {{ // {name}')
        for start in range(0, len(pixels), 12):
            source.append('    ' + ', '.join(f'0x{v:04x}' for v in pixels[start:start+12]) + ',')
        source.extend(['};', ''])
    source.extend(['const uint16_t *productIcon(uint16_t track) {',
                   '    switch (track) {'])
    source.extend(f'        case {track}: return icon{track};' for track, _, _ in icons)
    source.extend(['        default: return nullptr;', '    }', '}', ''])
    (ROOT / 'src' / 'product_icons.cpp').write_text('\n'.join(source), encoding='ascii')

    # A contact sheet to inspect the actual firmware artwork with antialiased previews.
    preview = Image.new('RGB', (4*224, 4*236), BACKGROUND)
    pd = ImageDraw.Draw(preview)
    font = ImageFont.truetype('arialbd.ttf', 20)
    for index, (_, name, image) in enumerate(icons):
        x,y = (index%4)*224,(index//4)*236
        preview.paste(image.resize((192,192), Image.Resampling.LANCZOS), (x+16,y+5))
        pd.text((x+112,y+201),name,fill='#254C39',font=font,anchor='ma')
    preview.save(ROOT / 'referencias' / 'Iconos-productos.png')


if __name__ == '__main__':
    main()
