#!/usr/bin/env python3
"""Import a PNG into an existing Canvas node in a loose MapleStory .img."""
import argparse
import os
import sys
import zlib
from pathlib import Path

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import img2wz as I
import imgcut as C
import png_export as E


def png_canvas(path):
    path = Path(path)
    if not path.is_file():
        raise E.ResourceError('PNG 文件不存在: %s' % path)
    with Image.open(path) as source:
        if source.format != 'PNG':
            raise E.ResourceError('输入文件不是 PNG 格式: %s' % path)
        if getattr(source, 'is_animated', False):
            raise E.ResourceError('输入文件是动态 PNG，Canvas 只支持静态图片: %s' % path)
        image = source.convert('RGBA')

    red, green, blue, alpha = image.split()
    bgra = Image.merge('RGBA', (blue, green, red, alpha)).tobytes()
    return image.width, image.height, 2, zlib.compress(bgra, 6)


def parse_origin(value):
    text = value.strip()
    if text.startswith('(') and text.endswith(')'):
        text = text[1:-1]
    parts = text.split(',')
    if len(parts) != 2:
        raise argparse.ArgumentTypeError('origin 格式应为 (x,y) 或 x,y')
    try:
        return tuple(int(part.strip()) for part in parts)
    except ValueError:
        raise argparse.ArgumentTypeError('origin 坐标必须是整数')


def set_origin(node, origin):
    for prop in node.props:
        if prop.name == 'origin':
            if prop.kind != 'vector':
                raise E.ResourceError('origin 节点不是向量: %s' % prop.kind)
            prop.value = origin
            return
    node.props.append(I.Prop('origin', 'vector', origin))


def save_props(img_path, props):
    expected = C.digest(props)
    data = C.write_img(props)
    if C.digest(I.read_block(data)) != expected:
        raise E.ResourceError('IMG 写回前回读校验失败，原文件未修改')

    def write(temporary):
        with open(temporary, 'wb') as output:
            output.write(data)
            output.flush()
            os.fsync(output.fileno())

    E.atomic_replace(img_path, write)


def import_png(picture, resource, origin=None):
    canvas = png_canvas(picture)
    img_path, node_path, props, node = E.locate(resource)
    if node.kind != 'canvas':
        raise E.ResourceError('资源节点不是 PNG/Canvas: %s (%s)' % (node_path, node.kind))

    old_width, old_height = node.value[:2]
    node.value = canvas
    if origin is not None:
        set_origin(node, origin)
    save_props(img_path, props)
    origin_text = '' if origin is None else '，origin=(%d,%d)' % origin
    print('导入成功: %s -> %s:%s (%dx%d -> %dx%d)%s，round-trip clean' %
          (picture, img_path, node_path, old_width, old_height, canvas[0], canvas[1], origin_text))


def add_png(picture, resource, origin=None):
    canvas = png_canvas(picture)
    img_path, parts = E.split_resource(resource)
    props = I.read_img(str(img_path))

    current = props
    walked = []
    for part in parts[:-1]:
        walked.append(part)
        node = next((item for item in current if item.name == part), None)
        if node is None:
            node = I.Prop(part, 'sub', None, [])
            current.append(node)
        elif node.kind != 'sub':
            raise E.ResourceError('资源路径中间节点不是目录: %s (%s)' % ('/'.join(walked), node.kind))
        current = node.props

    node_path = '/'.join(parts)
    if any(item.name == parts[-1] for item in current):
        raise E.ResourceError('节点已存在，-a 只用于新增: %s:%s（去掉 -a 可覆盖导入）' % (img_path, node_path))

    node = I.Prop(parts[-1], 'canvas', canvas)
    if origin is not None:
        set_origin(node, origin)
    current.append(node)
    save_props(img_path, props)
    origin_text = '' if origin is None else '，origin=(%d,%d)' % origin
    print('新增成功: %s -> %s:%s (%dx%d)%s，round-trip clean' %
          (picture, img_path, node_path, canvas[0], canvas[1], origin_text))


def update_origin(resource, origin):
    img_path, node_path, props, node = E.locate(resource)
    if node.kind != 'canvas':
        raise E.ResourceError('资源节点不是 PNG/Canvas: %s (%s)' % (node_path, node.kind))

    old_origin = next((prop.value for prop in node.props if prop.name == 'origin'), None)
    set_origin(node, origin)
    save_props(img_path, props)
    old_text = '无' if old_origin is None else '(%d,%d)' % old_origin
    print('坐标更新成功: %s:%s origin %s -> (%d,%d)，Canvas 未改动，round-trip clean' %
          (img_path, node_path, old_text, origin[0], origin[1]))


def main():
    parser = argparse.ArgumentParser(
        description='导入 PNG 并可选更新 origin，只更新已有 Canvas 的 origin，或用 -a 新增 Canvas 节点。',
        epilog='覆盖导入: python png_import.py -s "D:\\a.png" -d "UIWindow2.img\\BestClassEvent\\backgrnd" -c "(-23,90)"\n'
               '新增节点: python png_import.py -a -s "D:\\a.png" -d "D:\\a.img\\item\\a" -c "(0,0)"\n'
               '仅改坐标: python png_import.py -d "UIWindow2.img\\BestClassEvent\\backgrnd" -c "(-12,23)"')
    parser.add_argument('-a', '--add', action='store_true',
                        help='新增一个 Canvas 节点（节点已存在时报错，缺失的中间目录会自动创建）')
    parser.add_argument('-s', '--source', help='PNG 文件路径')
    parser.add_argument('-d', '--dest', help='目标资源: IMG 文件路径加节点路径')
    parser.add_argument('-c', '--coord', help='origin 坐标, 格式 (x,y) 或 x,y')
    parser.add_argument('arguments', nargs='*', metavar='PATH_OR_ORIGIN')
    args = parser.parse_args()
    try:
        if args.arguments:
            run_positional(parser, args)
        else:
            run_flags(parser, args)
    except argparse.ArgumentTypeError as error:
        parser.error(str(error))
    except Exception as error:
        print('失败: %s' % error, file=sys.stderr)
        return 1
    return 0


def run_flags(parser, args):
    origin = parse_origin(args.coord) if args.coord is not None else None
    if args.add:
        if not args.source or not args.dest:
            parser.error('-a 需要 -s PNG 文件和 -d 目标资源')
        add_png(args.source, args.dest, origin)
    elif args.source:
        if not args.dest:
            parser.error('导入需要 -d 目标资源')
        import_png(args.source, args.dest, origin)
    else:
        if not args.dest or origin is None:
            parser.error('仅改坐标需要 -d 目标资源和 -c 坐标')
        update_origin(args.dest, origin)


def run_positional(parser, args):
    arguments = args.arguments
    if len(arguments) == 2:
        resource, origin_text = arguments
        try:
            origin = parse_origin(origin_text)
        except argparse.ArgumentTypeError:
            import_png(resource, origin_text)
        else:
            update_origin(resource, origin)
    elif len(arguments) == 3:
        picture, resource, origin_text = arguments
        import_png(picture, resource, parse_origin(origin_text))
    else:
        parser.error('需要 2 个或 3 个位置参数')


if __name__ == '__main__':
    sys.exit(main())
