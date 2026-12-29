"""Draw the grocery toy icons and convert them to the screen's RGB565 format."""
from itertools import groupby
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

    def curved(self, start, curves, color):
        points = [start]
        x0, y0 = start
        for x1, y1, x2, y2, x3, y3 in curves:
            for step in range(1, 21):
                t = step / 20
                u = 1 - t
                points.append((u**3*x0 + 3*u*u*t*x1 + 3*u*t*t*x2 + t**3*x3,
                               u**3*y0 + 3*u*u*t*y1 + 3*u*t*t*y2 + t**3*y3))
            x0, y0 = x3, y3
        self.polygon(points, color)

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
    # A plump, heart-shaped berry with a pointed end, a leafy crown and golden seeds.
    i.curved((48, 28), [(29,15,12,25,14,44),(15,63,34,81,48,88),
                        (62,82,82,64,83,44),(85,25,67,15,48,28)], "#A82F35")
    i.curved((48, 28), [(30,17,15,26,17,43),(19,58,33,76,48,83),
                        (60,76,78,59,80,42),(81,25,67,18,48,28)], "#D9413D")
    i.curved((47,31), [(32,21,21,30,22,44),(22,55,33,67,43,72),
                        (51,63,61,44,55,34),(52,31,50,30,47,31)], "#EA554C")
    i.curved((22,40), [(23,29,33,25,41,29),(32,30,26,36,26,46),
                        (25,49,22,47,22,40)], "#F47B68")
    i.curved((66,31), [(78,35,79,47,74,55),(69,68,58,80,49,85),
                        (61,79,70,62,70,48),(70,41,68,35,66,31)], "#C33536")
    i.rect((46,9,52,30), "#3C7446", 3)
    i.curved((48,29), [(31,29,20,20,17,17),(31,16,41,18,48,27),
                        (39,17,40,10,46,6),(52,14,54,20,50,27),
                        (61,12,72,13,80,18),(72,28,62,31,52,30),
                        (59,34,61,39,60,44),(51,39,48,34,48,31),
                        (39,39,32,39,28,41),(30,34,40,30,48,29)], "#3F824B")
    i.line([(48,30),(38,24),(26,21)], "#6BAA5D", 2)
    i.line([(50,28),(63,21),(73,19)], "#76B76B", 2)
    for x, y in [(29,39),(45,38),(62,39),(74,45),(23,51),(37,50),
                 (55,50),(66,57),(29,63),(47,62),(57,69),(40,74),(49,80)]:
        i.ellipse((x-2.1,y-2.4,x+2.1,y+2.9), "#A52D32")
        i.ellipse((x-1.3,y-2.1,x+1.3,y+1.4), "#F5CB83")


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
    # Curved tapered horns, a rounded centre and overlapping layers of golden pastry.
    i.curved((9,67), [(9,42,23,21,48,18),(74,18,87,42,88,67),
                       (87,76,81,82,72,84),(78,69,69,58,60,55),
                       (53,63,43,63,36,55),(27,58,18,69,24,84),
                       (15,81,9,75,9,67)], "#9D5A2D")
    i.curved((11,64), [(14,43,27,23,48,22),(70,21,84,43,86,64),
                        (85,73,80,77,74,80),(76,67,69,54,60,51),
                        (53,58,43,58,36,51),(26,54,19,66,22,80),
                        (15,76,11,71,11,64)], "#D59A4C")
    i.curved((12,65), [(16,48,23,39,31,34),(34,43,35,49,36,53),
                        (27,56,19,67,22,79),(16,75,12,71,12,65)], "#B87937")
    i.curved((84,65), [(80,47,73,38,65,33),(61,42,61,48,60,53),
                        (70,56,77,67,74,79),(80,75,84,71,84,65)], "#BD803B")
    i.curved((24,35), [(30,25,40,20,48,21),(57,20,67,25,73,35),
                        (68,40,64,47,61,53),(54,61,43,61,35,53),
                        (32,47,29,40,24,35)], "#B97A35")
    i.curved((27,32), [(33,23,40,20,48,20),(57,20,64,23,69,32),
                        (65,39,61,45,59,52),(54,57,43,57,37,52),
                        (35,45,31,39,27,32)], "#E6AA58")
    i.curved((35,27), [(40,21,52,20,60,26),(59,34,57,41,54,49),
                        (50,52,45,52,41,49),(39,41,37,34,35,27)], "#F3C675")
    i.curved((41,25), [(45,23,51,23,55,25),(54,30,53,34,51,37),
                        (46,37,43,33,41,25)], "#F9D895")
    i.line([(19,48),(24,49),(30,53)], "#EDB66A", 2)
    i.line([(15,59),(20,60),(24,64)], "#EDB66A", 2)
    i.line([(77,48),(71,49),(66,53)], "#E8AE5F", 2)
    i.line([(82,59),(76,61),(72,65)], "#E8AE5F", 2)
    i.line([(38,26),(41,36),(43,46)], "#C98C44", 2)
    i.line([(58,26),(55,36),(53,46)], "#C98C44", 2)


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
        offsets, runs = [], []
        for start in range(0, len(pixels), SIZE):
            offsets.append(len(runs))
            for color, group in groupby(pixels[start:start + SIZE]):
                runs.extend((sum(1 for _ in group), color))
        for suffix, values in (("Rows", offsets), ("Runs", runs)):
            source.append(f'const uint16_t icon{track}{suffix}[] PROGMEM = {{ // {name}')
            for start in range(0, len(values), 12):
                source.append('    ' + ', '.join(f'0x{v:04x}' for v in values[start:start+12]) + ',')
            source.extend(['};', ''])
        source.extend([f'const ProductIcon icon{track} = {{icon{track}Rows, icon{track}Runs}};', ''])
    source.extend(['const ProductIcon *productIcon(uint16_t track) {',
                   '    switch (track) {'])
    source.extend(f'        case {track}: return &icon{track};' for track, _, _ in icons)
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
