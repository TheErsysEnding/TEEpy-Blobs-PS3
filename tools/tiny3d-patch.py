#!/usr/bin/env python3
"""Patcht eine Tiny3D-Quelle (github.com/wargio/tiny3d, lib/source) fuer TEEpy Blobs:

1. Doppelt gepufferte Vertices: tiny3d_Init(2 MB) teilt den Vertexspeicher in zwei Haelften und
   wechselt sie in tiny3d_Flip. Ungepatcht schreibt die PPU das naechste Bild ab Offset 0 in
   denselben Speicher, waehrend die RSX das gerade abgeschickte Bild noch daraus zeichnet: Teile
   des Bildes fehlen (in RPCS3 gesehen: Logo, Untertitel und Menue-Panel auf dem Titelbild).
2. Befehlspuffer 1 MB statt 64 KB.

Wie in TEEpy Birds ("gepatchte Tiny3D: doppelt gepufferte Vertices, 1 MB Befehlspuffer").

python3 tools/tiny3d-patch.py ~/src/tiny3d/lib/source && make -C ~/src/tiny3d/lib install
"""
import os
import sys

src = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser("~/src/tiny3d/lib/source")
t = os.path.join(src, "tiny3d.c")
r = os.path.join(src, "rsxutil.c")

s = open(t, encoding="latin-1").read()
if "TEEPY_DOPPELPUFFER" in s:
    print("tiny3d.c schon gepatcht")
else:
    def rep(old, new, count=1):
        global s
        if s.count(old) != count:
            raise SystemExit("Stelle nicht eindeutig: %r (%d)" % (old, s.count(old)))
        s = s.replace(old, new)

    rep("static int pos_rsx_vertex = 0;          // offset to vertex memory\n",
        "static int pos_rsx_vertex = 0;          // offset to vertex memory\n"
        "/* TEEPY_DOPPELPUFFER: Haelfte des Vertexspeichers fuer dieses Bild und ihr Ende */\n"
        "static int vertex_half = 0;\n"
        "static int vertex_end = 512*1024;\n")
    rep("    rsx_vertex = rsxtiny_MemAlign(64, vertex_buff_size);\n\n    pos_rsx_vertex = 0;\n",
        "    rsx_vertex = rsxtiny_MemAlign(64, vertex_buff_size);\n\n    pos_rsx_vertex = 0;\n"
        "    vertex_half = 0;\n    vertex_end = (size_rsx_vertex / 2) & ~63;\n")
    rep("    if(pos_rsx_vertex > (size_rsx_vertex - 1024)) {",
        "    if(pos_rsx_vertex > (vertex_end - 1024)) {")
    rep("    pos_rsx_vertex = 0;\n    current_shader = -1;\n    polygon = -1;\n    off_head_vertex = off_start_vertex = 0;\n",
        "    /* TEEPY_DOPPELPUFFER: die andere Haelfte - die RSX zeichnet das eben abgeschickte Bild noch */\n"
        "    vertex_half ^= 1;\n"
        "    pos_rsx_vertex = vertex_half ? ((size_rsx_vertex / 2) & ~63) : 0;\n"
        "    vertex_end = vertex_half ? size_rsx_vertex : ((size_rsx_vertex / 2) & ~63);\n"
        "    current_shader = -1;\n    polygon = -1;\n    off_head_vertex = off_start_vertex = pos_rsx_vertex;\n")
    open(t, "w", encoding="latin-1", newline="\n").write(s)
    print("tiny3d.c gepatcht")

u = open(r, encoding="latin-1").read()
if "rsxtiny_Init(0x100000," in u:
    print("rsxutil.c schon gepatcht")
else:
    if u.count("rsxtiny_Init(0x10000,") != 1:
        raise SystemExit("rsxutil.c: Stelle nicht gefunden")
    u = u.replace("rsxtiny_Init(0x10000,", "rsxtiny_Init(0x100000,")
    open(r, "w", encoding="latin-1", newline="\n").write(u)
    print("rsxutil.c gepatcht (Befehlspuffer 1 MB)")
