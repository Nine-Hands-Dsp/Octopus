# Icônes des boutons CC, batterie et piano roll de la fenêtre MIDI de REAPER : 3 états côte à côte (repos, survol, allumé), 100 / 150 / 200 %
import cairocffi as cairo, math, os
out = os.path.join(os.path.dirname(__file__), '..', 'reaper')
def rrect(c, x, y, w, h, r):
    c.new_sub_path()
    for cx, cy, a in ((x+w-r, y+r, -90), (x+w-r, y+h-r, 0), (x+r, y+h-r, 90), (x+r, y+r, 180)):
        c.arc(cx, cy, r, math.radians(a), math.radians(a+90))
    c.close_path()
def pedals(c, col):
    c.set_source_rgb(*col); c.set_line_width(2); c.set_line_join(cairo.LINE_JOIN_MITER)
    pts = [(4,13),(8,13),(8,5),(14,5),(14,13),(17,13),(17,5),(23,5),(23,13),(26,13)]
    c.move_to(*pts[0]); [c.line_to(*p) for p in pts[1:]]; c.stroke()
    c.arc(15, 21.5, 5, 0, 7); c.stroke()
    c.arc(15, 21.5, 2.4, 0, 7); c.fill()
def drum(c, col):                                   # caisse claire de face : peau, fût, tirants
    c.set_source_rgb(*col); c.set_line_width(2); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_cap(cairo.LINE_CAP_ROUND)
    def ell(cy, a, b):
        c.save(); c.translate(15, cy); c.scale(10, 3.6); c.arc(0, 0, 1, a, b); c.restore()
    c.new_path(); ell(10, 0, 2 * math.pi); c.close_path(); c.stroke()
    c.new_path(); c.move_to(5, 10); c.line_to(5, 20); c.stroke()
    c.new_path(); c.move_to(25, 10); c.line_to(25, 20); c.stroke()
    c.new_path(); ell(20, 0, math.pi); c.stroke()
    c.set_line_width(1.5)
    for x, y in ((10, 14.4), (15, 15.2), (20, 14.4)): c.move_to(x, y + 1); c.line_to(x, y + 6.6); c.stroke()
def piano(c, col):                                  # clavier à gauche, notes à droite
    c.set_source_rgb(*col); c.set_line_width(1.6); c.set_line_join(cairo.LINE_JOIN_MITER); c.set_line_cap(cairo.LINE_CAP_BUTT)
    c.rectangle(4.8, 5.8, 6.4, 18.4); c.stroke()
    for y in (10.4, 15, 19.6): c.rectangle(4.8, y - 1.3, 3.8, 2.6); c.fill()
    for x, y, w in ((13.5, 5.5, 6), (18, 10, 8), (13.5, 14.5, 5), (20, 14.5, 6), (15.5, 19, 9)): c.rectangle(x, y, w, 3); c.fill()
for base, glyph in (('nh_pedales_cc', pedals), ('nh_mode_drum', drum), ('nh_mode_piano', piano)):
  for name, k in ((base + '.png', 1), (base + '_150.png', 1.5), (base + '_200.png', 2)):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(90*k), int(30*k)); c = cairo.Context(s); c.scale(k, k)
    glyph(c, (.84,.85,.875))
    c.save(); c.translate(30, 0); glyph(c, (1,1,1)); c.restore()
    c.save(); c.translate(60, 0)
    g = cairo.LinearGradient(0, 1, 0, 29); g.add_color_stop_rgb(0, .949,.773,.51); g.add_color_stop_rgb(1, .851,.663,.388)
    rrect(c, 1, 1, 28, 28, 3); c.set_source(g); c.fill(); glyph(c, (.10,.094,.078)); c.restore()
    s.write_to_png(os.path.join(out, name))
