"""make_harness.py dxgi_draw.c OUT.c TEST.c: Tsuki's own presenter test, up to its
main(), with our test program after it. The stand-in for libswscale is taken out,
since 8-bit streams need the real one, and the last picture is kept as floats."""
import sys
source, out, test = sys.argv[1:]
text = open(source, encoding="utf-8").read()
text = text[:text.index("int main(void) {")]
text = text[:text.index("static int scaler;")] + text[text.index("void av_free(void *p)"):]
def change(old, new):
    global text
    assert text.count(old) == 1, old
    text = text.replace(old, new)
change('#include "../dxgi.c"', '#include "dxgi.c"')
change("static UINT shown_w, shown_h;", "static UINT shown_w, shown_h;\nstatic float (*seen)[3];")
change("  shown = realloc(shown, shown_w * shown_h * 4);\n",
       "  shown = realloc(shown, shown_w * shown_h * 4);\n  seen = realloc(seen, shown_w * shown_h * sizeof(*seen));\n")
change("      shown[y * shown_w + x] = d.Format",
       "      for (int k = 0; k < 3; ++k) seen[y * shown_w + x][k] = d.Format == DXGI_FORMAT_R10G10B10A2_UNORM ?\n"
       "        (c >> 10 * k & 1023) / 1023.f : (c >> 8 * k & 255) / 255.f;\n      shown[y * shown_w + x] = d.Format")
open(out, "w", encoding="utf-8", newline="\n").write(text + open(test, encoding="utf-8").read())
