# Icône du bouton « Pédales » de la fenêtre MIDI de REAPER : 3 états côte à côte (repos, survol, allumé), 100 / 150 / 200 %
import cairocffi as cairo, math, os
out = os.path.join(os.path.dirname(__file__), '..', 'reaper')
def rrect(c, x, y, w, h, r):
    c.new_sub_path()
    for cx, cy, a in ((x+w-r, y+r, -90), (x+w-r, y+h-r, 0), (x+r, y+h-r, 90), (x+r, y+r, 180)):
        c.arc(cx, cy, r, math.radians(a), math.radians(a+90))
    c.close_path()
def glyph(c, col):
    c.set_source_rgb(*col); c.set_line_width(2); c.set_line_join(cairo.LINE_JOIN_MITER)
    pts = [(4,13),(8,13),(8,5),(14,5),(14,13),(17,13),(17,5),(23,5),(23,13),(26,13)]
    c.move_to(*pts[0]); [c.line_to(*p) for p in pts[1:]]; c.stroke()
    c.arc(15, 21.5, 5, 0, 7); c.stroke()
    c.arc(15, 21.5, 2.4, 0, 7); c.fill()
for name, k in (('nh_pedales_cc.png', 1), ('nh_pedales_cc_150.png', 1.5), ('nh_pedales_cc_200.png', 2)):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(90*k), int(30*k)); c = cairo.Context(s); c.scale(k, k)
    glyph(c, (.84,.85,.875))
    c.save(); c.translate(30, 0); glyph(c, (1,1,1)); c.restore()
    c.save(); c.translate(60, 0)
    g = cairo.LinearGradient(0, 1, 0, 29); g.add_color_stop_rgb(0, .949,.773,.51); g.add_color_stop_rgb(1, .851,.663,.388)
    rrect(c, 1, 1, 28, 28, 3); c.set_source(g); c.fill(); glyph(c, (.10,.094,.078)); c.restore()
    s.write_to_png(os.path.join(out, name))
