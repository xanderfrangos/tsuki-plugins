import sys
src=open(sys.argv[1],encoding='utf-8').read()
head=src[:src.index('int main(void) {')]
a=head.index('static int scaler;'); b=head.index('void av_free(void *p)')
head=head[:a]+head[b:]          # use the real libswscale for 8-bit streams
head=head.replace('#include "../dxgi.c"','#include "dxgi.c"')
head=head.replace('static UINT shown_w, shown_h;','static UINT shown_w, shown_h;\nstatic float *green;')
k='  shown = realloc(shown, shown_w * shown_h * 4);\n'
assert k in head
head=head.replace(k,k+'  green = realloc(green, shown_w * shown_h * sizeof(float));\n')
k2='      shown[y * shown_w + x] = d.Format'
assert k2 in head
head=head.replace(k2,'      green[y * shown_w + x] = d.Format == DXGI_FORMAT_R10G10B10A2_UNORM ? (c >> 10 & 1023) / 1023.f : (c >> 8 & 255) / 255.f;\n'+k2)
open(sys.argv[2],'w',encoding='utf-8',newline='\n').write(head+open(sys.argv[3],encoding='utf-8').read())
