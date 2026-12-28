#!/usr/bin/env python3
"""Compose every pet's stand0 first frame into a single overview sheet."""
import argparse
import glob
import os
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import img2wz as I
import png_export as P

DEFAULT_PET_DIR = os.path.join(HERE, '..', 'resources', 'Data', 'Item', 'Pet')
DEFAULT_STRING_XML = os.path.join(
    HERE, '..', '..', 'MapleServerAndroid', 'assets', 'wz', 'String.wz', 'Pet.img.xml')
DEFAULT_OUTPUT = os.path.join(HERE, '..', '..', 'pet_stand0_sheet.png')

FONT_CANDIDATES = [
    '/System/Library/Fonts/STHeiti Medium.ttc',
    '/System/Library/Fonts/Supplemental/Arial Unicode.ttf',
    '/System/Library/Fonts/PingFang.ttc',
]


def load_font(size, font_path=None):
    candidates = [font_path] if font_path else []
    candidates.extend(FONT_CANDIDATES)
    for path in candidates:
        if path and os.path.exists(path):
            try:
                return ImageFont.truetype(path, size)
            except OSError:
                pass
    return ImageFont.load_default()


def load_pet_names(xml_path):
    names = {}
    if not xml_path or not os.path.exists(xml_path):
        return names
    root = ET.parse(xml_path).getroot()
    for pet in root.findall('imgdir'):
        pet_id = pet.get('name', '')
        for field in pet.findall('string'):
            if field.get('name') == 'name':
                names[pet_id] = field.get('value', '')
    return names


def find_canvas(stand_node):
    frames = {child.name: child for child in stand_node.props}
    frame = frames.get('0')
    if frame is None and stand_node.props:
        frame = stand_node.props[0]
    return frame if frame is not None and frame.kind == 'canvas' else None


def checker(size, tile=6):
    image = Image.new('RGBA', size, (226, 232, 240, 255))
    draw = ImageDraw.Draw(image)
    for y in range(0, size[1], tile):
        for x in range(0, size[0], tile):
            if ((x // tile) + (y // tile)) % 2:
                draw.rectangle([x, y, x + tile - 1, y + tile - 1], fill=(203, 213, 225, 255))
    return image


def build_sheet(pet_dir, string_xml, output, columns=8, cell_w=160, cell_h=142,
                img_h=94, scale_limit=2.0, font_path=None):
    names = load_pet_names(string_xml)
    paths = sorted(glob.glob(os.path.join(pet_dir, '*.img')))
    if not paths:
        raise RuntimeError('未找到宠物资源: %s' % pet_dir)

    entries = []
    for path in paths:
        props = I.read_img(path)
        stand = next((prop for prop in props if prop.name == 'stand0'), None)
        if stand is None:
            continue
        canvas = find_canvas(stand)
        if canvas is None:
            continue
        pet_id = Path(path).stem
        entries.append((pet_id, names.get(pet_id, ''), canvas))

    rows = (len(entries) + columns - 1) // columns
    sheet = Image.new('RGBA', (columns * cell_w, rows * cell_h), (241, 245, 249, 255))
    draw = ImageDraw.Draw(sheet)
    name_font = load_font(13, font_path)
    id_font = load_font(11, font_path)
    pad = 8
    img_w = cell_w - pad * 2
    img_h = img_h

    for index, (pet_id, pet_name, canvas) in enumerate(entries):
        col = index % columns
        row = index // columns
        x0 = col * cell_w
        y0 = row * cell_h

        draw.rectangle([x0, y0, x0 + cell_w - 1, y0 + cell_h - 1],
                       fill=(248, 250, 252, 255), outline=(148, 163, 184, 255))
        draw.rectangle([x0 + pad, y0 + pad, x0 + pad + img_w - 1, y0 + pad + img_h - 1],
                       fill=None, outline=(203, 213, 225, 255))

        bg = checker((img_w, img_h))
        sprite = P.canvas_image(canvas)
        scale = min(scale_limit, img_w / sprite.width, img_h / sprite.height)
        if scale != 1.0:
            resample = Image.Resampling.NEAREST if scale > 1 else Image.Resampling.LANCZOS
            sprite = sprite.resize(
                (max(1, int(round(sprite.width * scale))),
                 max(1, int(round(sprite.height * scale)))),
                resample)
        offset = ((img_w - sprite.width) // 2, (img_h - sprite.height) // 2)
        bg.alpha_composite(sprite, offset)
        sheet.paste(bg, (x0 + pad, y0 + pad))

        label_x = x0 + pad
        label_y = y0 + pad + img_h + 4
        draw.text((label_x, label_y), pet_id, font=id_font, fill=(71, 85, 105, 255))
        draw.text((label_x, label_y + 15), pet_name or '(未命名)', font=name_font,
                  fill=(15, 23, 42, 255))

    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output)
    print('共 %d 个宠物 -> %s (%dx%d)' % (len(entries), output, sheet.width, sheet.height))
    for pet_id, pet_name, _ in entries:
        print('%s %s' % (pet_id, pet_name))


def main():
    parser = argparse.ArgumentParser(description='把全部宠物 stand0 首帧拼成一张总览图')
    parser.add_argument('--pet-dir', default=os.path.normpath(DEFAULT_PET_DIR))
    parser.add_argument('--string-xml', default=os.path.normpath(DEFAULT_STRING_XML))
    parser.add_argument('-o', '--output', default=os.path.normpath(DEFAULT_OUTPUT))
    parser.add_argument('--columns', type=int, default=8)
    parser.add_argument('--scale', type=float, default=2.0)
    parser.add_argument('--font', default=None)
    args = parser.parse_args()
    build_sheet(args.pet_dir, args.string_xml, args.output, columns=args.columns,
                scale_limit=args.scale, font_path=args.font)


if __name__ == '__main__':
    main()
