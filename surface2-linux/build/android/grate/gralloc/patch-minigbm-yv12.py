#!/usr/bin/env python3
"""Give YV12 buffers of minigbm gbm_mesa (GloDroid, armhf) real plane metadata.

gbm_mesa_bo_create() allocates HAL_PIXEL_FORMAT_YV12 (DRM_FORMAT_YVU420_ANDROID)
as one R8 buffer of height*3/2 rows and then describes it with
drv_bo_from_format(bo, stride, height*3/2, DRM_FORMAT_R8): plane 0 covers the
whole buffer, planes 1 and 2 keep offset/stride/size 0.  Mapper 4 then gives
lockYCbCr callers (the external camera HAL) Cb = Cr = Y with chroma stride 0,
so the HAL writes all chroma rows over the first luma row and the picture has
no colour.  The patch makes the call drv_bo_from_format(bo, stride, height,
DRM_FORMAT_YVU420_ANDROID) for YV12 only (Android's YV12 layout: Y, Cr, Cb,
chroma stride ALIGN(stride/2, 16)), which is exactly the allocated size.

d0e4  990e  ldr r1,[sp,#56]     stride from the allocator
d0e6  9a0a  ldr r2,[sp,#40]     allocated rows (height*3/2 for YV12)
d0e8  4546  cmp r6,r8           format == YVU420_ANDROID ?
d0ea  bf08  it eq
d0ec  463a  moveq r2,r7         r7 = height argument
d0ee  4658  mov r0,fp           bo
d0f0  4633  mov r3,r6           requested format (was R8 for YV12)
and before the allocation
d088  4630  mov r0,r6           bo->meta.num_planes = num_planes(YVU420_ANDROID) = 3
                                (was num_planes(R8) = 1: the gralloc handle only
                                copies meta.num_planes planes, and every plane
                                then gets its own fd of the same buffer)
The importing side (gbm_mesa_bo_import) is left alone: it still treats the
buffer as one R8 plane, Mapper 4 takes the plane layout from the handle.
usage: patch-minigbm-yv12.py <in .so> <out .so>
"""
import hashlib, sys

src, dst = sys.argv[1], sys.argv[2]
data = bytearray(open(src, 'rb').read())
assert hashlib.md5(data).hexdigest() == '18de8399863cc62a84ddd3d8a1932a03', 'unexpected input'
OFF = 0xd0e4 - 0x1000          # second LOAD segment: vaddr 0x68a0 at file 0x58a0
old = bytes.fromhex('0a9a4645 0e9918bf 34465846 2346'.replace(' ', ''))
new = bytes.fromhex('0e990a9a 464508bf 3a465846 3346'.replace(' ', ''))
assert data[OFF:OFF + 14] == old, data[OFF:OFF + 14].hex()
data[OFF:OFF + 14] = new
OFF2 = 0xd088 - 0x1000
assert data[OFF2:OFF2 + 2] == bytes.fromhex('2046'), data[OFF2:OFF2 + 2].hex()
data[OFF2:OFF2 + 2] = bytes.fromhex('3046')
open(dst, 'wb').write(data)
print('patched', dst, hashlib.md5(data).hexdigest())
