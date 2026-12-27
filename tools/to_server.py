#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""to_server.py —— 把 resources/Data 里的 loose .img 转成服务端 assets/wz 的 XML 并同步。

用法：
    to_server.py                          # 全量：整棵 Data 转成 XML，覆盖 assets/wz 对应文件
    to_server.py <img路径> [<img路径>…]   # 只转指定 .img

路径映射与 assets/wz 逐路径一致：
    resources/Data/<分类>/<相对>/<名>.img  ->  assets/wz/<分类>.wz/<相对>/<名>.img.xml

转换走项目既定链路：img2wz（loose img -> PKG1 wz，IV=ems/版本 83）-> wz2xml（wz -> XML 目录树，
只导元数据）。可选 --to <目录> 把产物写到别处（干跑/校验用），默认写进仓库的 assets/wz。

服务端排除清单（SERVER_SKIP，2026-11 按 server-core 全量静态引用分析定下）：
这些 XML 服务端代码永远不会打开，转换时被跳过；全量同步还会把目标树里已存在的这些文件
以及「本地 Data 已没有对应 img」的孤儿 XML 一并删掉，删图后不用再手工清服务端。

按 XML 的处理方式分三类（2026-12 补充）：
- 完全不会被打开：进 SKIP_* / KEEP_FILES，转换时跳过；
- 只用到文件名（Character/Face、Character/Hair）：不逐文件导出，聚合成单个
  List.img.xml 清单（服务端 StyleAvailability 读清单里的文件名），见 MANIFEST_DIRS；
- 内容会被读取：完整保留 XML 内容，不做节点裁剪。
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = HERE                                   # img2wz.py / wz2xml.py 及其依赖都在本目录
IMG2WZ = os.path.join(TOOLS, "img2wz.py")
WZ2XML = os.path.join(TOOLS, "wz2xml.py")
DATA = r"F:/Code/MapleAndroid/MapleClientAndroid/resources/Data"
# 服务端唯一的资源副本：桌面（run-windows.bat 的 -Dmaple.assets）和 Android 壳
# （app/build.gradle 的 srcDirs = ['../assets']）都读这一份，不再是 app/src/main/assets。
SERVER_WZ = r"F:/Code/MapleAndroid/MapleServerAndroid/assets/wz"
PY = sys.executable
JOBS = "6"

sys.path.insert(0, HERE)
from imgcheck import bad_paths, report

# 服务端不读的 XML（2026-11 按 server-core 全部 getData/WZFiles 引用静态分析定下）。
# rel 形如 <分类>.wz/<相对>/<名>.img.xml。
SKIP_DIRS = ("Base.wz", "Effect.wz", "Morph.wz", "Sound.wz", "TamingMob.wz")   # 整归档零引用
SKIP_SUBTREES = ("Map.wz/Back", "Map.wz/Tile", "Map.wz/WorldMap", "Character.wz/Afterimage")  # 运行时零引用；Obj 启动全扫，保留
SKIP_FILES = {  # 文件名永远匹配不上运行时查找路径、且无任何字面量引用
    "Map.wz/Effect.img.xml", "Map.wz/MapHelper.img.xml", "Map.wz/Physics.img.xml",  # Map.wz 根散文件，代码零引用
    "Skill.wz/BFSkill.img.xml", "Skill.wz/ItemSkill.img.xml",  # loadAllSkills 只收 <=8 字符文件名，这三个也没人显式打开
    "Item.wz/Special/MaplePoint.img.xml",  # getItemData 只比对 4/7 位纯数字文件名
}
KEEP_FILES = {  # 这几个分类只有列出的文件会被打开，其余一律不算在用
    "UI.wz": {"UIWindow.img.xml", "UIWindow2.img.xml"},
    "String.wz": {"Cash.img.xml", "Consume.img.xml", "Eqp.img.xml", "Etc.img.xml", "Ins.img.xml",
                  "Map.img.xml", "Mob.img.xml", "Npc.img.xml", "Pet.img.xml", "Skill.img.xml"},
    "Etc.wz": {"CashPackage.img.xml", "Commodity.img.xml", "ItemMake.img.xml",
               "MakeCharInfo.img.xml", "MapNeighbors.img.xml", "OXQuiz.img.xml"},
    "Quest.wz": {"Act.img.xml", "Check.img.xml", "QuestInfo.img.xml"},
}
MANIFEST_DIRS = {  # Data 目录 -> 聚合后的服务端清单（服务端只读这些文件的名字，不读 XML 内容）
    "Character/Face": "Character.wz/Face/List.img.xml",
    "Character/Hair": "Character.wz/Hair/List.img.xml",
}


def skipped(rel):
    """rel 用正斜杠，形如 Map.wz/Back/xxx.img.xml。"""
    if rel in SKIP_FILES:
        return True
    top, _, rest = rel.partition("/")
    if top in SKIP_DIRS:
        return True
    if top == "Character.wz" and "/" not in rest:
        return True  # 顶层散文件：getItemData 只遍历子目录，永远打不开
    if any(rel.startswith(d + "/") for d in SKIP_SUBTREES):
        return True
    keep = KEEP_FILES.get(top)
    return keep is not None and rest not in keep


def manifest_dir_of_data(data_rel):
    """data_rel 形如 Character/Face/00020000.img；命中清单目录时返回该目录，否则 None。"""
    d = os.path.dirname(data_rel.replace(os.sep, "/"))
    return d if d in MANIFEST_DIRS else None


def in_manifest_output(rel):
    """rel 是转换产物里属于清单目录的逐文件 XML（发布时要忽略）。"""
    return any(rel.startswith(os.path.dirname(m) + "/") for m in MANIFEST_DIRS.values())


def manifest_xml(names):
    lines = ['<?xml version="1.0" encoding="UTF-8" standalone="yes"?>', '<imgdir name="List.img">']
    lines += ['  <string name="%d" value="%s"/>' % (i, n) for i, n in enumerate(names)]
    lines.append('</imgdir>')
    return "\n".join(lines) + "\n"


PALETTE_STEPS = {"Character/Hair": 1, "Character/Face": 100}


def palette_color_names(src_dir, names, step=1):
    """Colour-template styles keep only their base image; `_palette` lists the other colour ids."""
    import img2wz
    extra = set()
    for n in names:
        stem = n[:-4]
        if not stem.isdigit() or (int(stem) // step) % 10 != 0:
            continue
        try:
            props = img2wz.read_img(os.path.join(src_dir, n))
        except Exception:
            continue
        pal = next((p for p in props if p.name == "_palette"), None)
        if pal is None or pal.kind != "sub":
            continue
        style = int(stem)
        for entry in pal.props:
            if entry.kind == "str" and entry.name.isdigit():
                extra.add("%08d.img" % (style + int(entry.name) * step))
    return extra


def write_manifest(to_root, data_rel_dir):
    """按 Data 目录里现有的 img 文件名重写 List.img.xml，并清掉该目录旧的逐文件 XML。"""
    manifest_rel = MANIFEST_DIRS[data_rel_dir]
    src_dir = os.path.join(DATA, *data_rel_dir.split("/"))
    names = sorted(n for n in os.listdir(src_dir) if n.endswith(".img")) if os.path.isdir(src_dir) else []
    if not names:
        print("  清单目录不存在或没有 img，跳过: %s" % data_rel_dir)
        return 0
    if data_rel_dir in PALETTE_STEPS:
        extra = palette_color_names(src_dir, names, PALETTE_STEPS[data_rel_dir]) - set(names)
        if extra:
            names = sorted(set(names) | extra)
            print("  调色板式配色补记 %d 个文件名" % len(extra))

    dst = os.path.join(to_root, *manifest_rel.split("/"))
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(manifest_xml(names))

    removed = 0
    out_dir = os.path.dirname(dst)
    for fn in os.listdir(out_dir):
        if fn.endswith(".img.xml") and fn != os.path.basename(dst):
            try:
                os.remove(os.path.join(out_dir, fn))
                removed += 1
            except OSError:
                pass
    print("  写入清单 %s（%d 个文件名%s）"
          % (manifest_rel, len(names), "，清理 %d 个旧分文件" % removed if removed else ""))
    return 1


def xml_rel(data_rel):
    """resources/Data 相对路径 -> assets/wz 相对路径（x.img -> x.img.xml）。"""
    head, _, rest = data_rel.replace(os.sep, "/").partition("/")
    return head + ".wz/" + rest + ".xml"


def run(cmd):
    print("  $ " + " ".join(cmd), flush=True)
    r = subprocess.run(cmd, capture_output=True, encoding="utf-8", errors="replace", cwd=TOOLS)
    tail = (r.stdout or "").strip().splitlines()
    for line in tail[-6:]:
        print("    " + line)
    if r.returncode != 0:
        sys.stderr.write(r.stderr or "")
        raise SystemExit("命令失败：%s" % " ".join(cmd))
    return r


def parse_args(argv):
    to = SERVER_WZ
    files = []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ("--to", "-t"):
            i += 1
            to = os.path.abspath(argv[i])
        else:
            files.append(a)
        i += 1
    return to, files


def stage_selected(paths):
    """把选中的 img 按相对路径拷进一个临时 Data 树，img2wz 只按里面出现的分类产 wz。"""
    stage = tempfile.mkdtemp(prefix="to_server_sel_")
    data_dir = os.path.join(stage, "Data")
    cats = set()
    staged = []
    manifest_dirs = set()
    for t in paths:
        ap = os.path.abspath(t.replace("\\", "/"))
        rel = os.path.relpath(ap, DATA)
        if rel.startswith(".."):
            print("  跳过（不在 resources/Data 下）: %s" % t)
            continue
        if not ap.endswith(".img"):
            print("  跳过（不是 .img）: %s" % t)
            continue
        if not os.path.isfile(ap):
            print("  跳过（本地文件不存在）: %s" % t)
            continue
        rel = rel.replace(os.sep, "/")
        mdir = manifest_dir_of_data(rel)
        if mdir:
            manifest_dirs.add(mdir)
            continue
        if skipped(xml_rel(rel)):
            print("  跳过（服务端排除清单里，本来就不转）: %s" % t)
            continue
        dest = os.path.join(data_dir, rel)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        shutil.copy2(ap, dest)
        staged.append(dest)
        cats.add(rel.split("/", 1)[0])
    if not staged and not manifest_dirs:
        shutil.rmtree(stage, ignore_errors=True)
        raise SystemExit("没有可转换的 .img")
    return stage, data_dir, sorted(cats), staged, sorted(manifest_dirs)


def convert(data_dir, stage):
    wz_out = os.path.join(stage, "wz")
    xml_out = os.path.join(stage, "xml")
    os.makedirs(wz_out, exist_ok=True)
    os.makedirs(xml_out, exist_ok=True)
    run([PY, IMG2WZ, data_dir, "-o", wz_out, "--iv", "ems", "--version", "83", "--jobs", JOBS])
    run([PY, WZ2XML, wz_out, "-o", xml_out, "--iv", "ems", "--version", "83", "--jobs", JOBS])
    return xml_out


def publish(xml_out, to_root):
    n = skip = agg = 0
    for root, _, names in os.walk(xml_out):
        for fn in names:
            if not fn.endswith(".img.xml"):
                continue
            src = os.path.join(root, fn)
            rel = os.path.relpath(src, xml_out).replace(os.sep, "/")
            if in_manifest_output(rel):
                agg += 1
                continue
            if skipped(rel):
                skip += 1
                continue
            dst = os.path.join(to_root, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            n += 1
    return n, skip, agg


def sweep(to_root, expected):
    """全量模式发布后的镜像清理：删掉排除清单残留 + Data 已无对应 img 的孤儿 XML，并收空目录。"""
    removed = held = 0
    dirs = set()
    for root, _, names in os.walk(to_root):
        for fn in names:
            if not fn.endswith(".img.xml"):
                continue
            p = os.path.join(root, fn)
            rel = os.path.relpath(p, to_root).replace(os.sep, "/")
            dirs.add(root)
            if rel in expected:
                continue
            try:
                os.remove(p)
                removed += 1
            except OSError:
                held += 1
                print("  删不掉（可能正被运行中的服务端占用）: %s" % rel)
    for d in sorted(dirs, key=lambda x: -x.count(os.sep)):
        try:
            os.rmdir(d)
        except OSError:
            pass
    return removed, held


def main():
    t0 = time.time()
    to_root, files = parse_args(sys.argv[1:])

    if not os.path.isfile(IMG2WZ) or not os.path.isfile(WZ2XML):
        raise SystemExit("找不到转换工具：%s / %s" % (IMG2WZ, WZ2XML))
    os.makedirs(to_root, exist_ok=True)

    cleanup = None
    expected = None
    manifest_dirs = []
    if files:
        stage, data_dir, cats, check, manifest_dirs = stage_selected(files)
        cleanup = stage
        print("选中 %d 个 img，涉及分类：%s%s" % (
            len(files), ",".join(cats) or "-",
            "，清单目录：%s" % ",".join(manifest_dirs) if manifest_dirs else ""))
    else:
        stage = tempfile.mkdtemp(prefix="to_server_all_")
        cleanup = stage
        data_dir = DATA            # 全量：直接读 Data，img2wz 逐分类产 wz
        print("全量同步：整棵 resources/Data -> %s" % to_root)
        check = []
        expected = set()
        for root, _, names in os.walk(DATA):
            for n in names:
                if not n.endswith(".img"):
                    continue
                p = os.path.join(root, n)
                check.append(p)
                rel = os.path.relpath(p, DATA).replace(os.sep, "/")
                if manifest_dir_of_data(rel):
                    continue
                xrel = xml_rel(rel)
                if not skipped(xrel):
                    expected.add(xrel)
        for mdir, manifest_rel in MANIFEST_DIRS.items():
            src_dir = os.path.join(DATA, *mdir.split("/"))
            if os.path.isdir(src_dir) and any(n.endswith(".img") for n in os.listdir(src_dir)):
                expected.add(manifest_rel)
        manifest_dirs = sorted(MANIFEST_DIRS)

    try:
        # 转换前先验 IV：外部编辑器导出的 IV=0 img 在 img2wz 那步会静默产出错树
        bad = bad_paths(check)
        if bad:
            report(bad, '转换')
            sys.exit(1)
        n = skip = agg = 0
        if check:
            xml_out = convert(data_dir, stage)
            n, skip, agg = publish(xml_out, to_root)
        for mdir in manifest_dirs:
            n += write_manifest(to_root, mdir)
        if expected is not None:
            removed, held = sweep(to_root, expected)
            print("完成：写入 %d 个 XML（排除清单跳过 %d，清单目录忽略逐文件 %d），"
                  "清理 %d 个残留/孤儿（删不掉 %d），用时 %.1fs"
                  % (n, skip, agg, removed, held, time.time() - t0))
        else:
            print("完成：写入 %d 个 XML 到 %s（排除清单跳过 %d），用时 %.1fs"
                  % (n, to_root, skip, time.time() - t0))
    finally:
        if cleanup:
            shutil.rmtree(cleanup, ignore_errors=True)


if __name__ == "__main__":
    main()
