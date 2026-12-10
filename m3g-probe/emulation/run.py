"""Minimal headless Libretro runner for the Azahar software graphics option."""
import ctypes as C
import os
import sys
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parent
output = Path(os.environ.get('NJ_OUTPUT_DIR', root)).resolve()
output.mkdir(parents=True, exist_ok=True)
data = output / 'userdata'
data.mkdir(exist_ok=True)
core = C.CDLL(str(Path(os.environ.get('NJ_AZAHAR_CORE', root / 'azahar_libretro.so')).resolve()))
class Game(C.Structure):
    _fields_ = [('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
class Variable(C.Structure):
    _fields_ = [('key',C.c_char_p),('value',C.c_char_p)]
core.retro_load_game.argtypes = [C.POINTER(Game)]
core.retro_load_game.restype = C.c_bool
base = str(data).encode()
options = {b'citra_graphics_api':b'Software', b'citra_is_new_3ds':os.environ.get('NJ_3DS_MODEL', 'New 3DS').encode()}
buttons = {int(k): int(v) for k,v in (pair.split(":") for pair in os.environ.get("NJ_BUTTONS", "180:8,181:8,182:8,480:8,481:8,482:8").split(",") if pair)}
fmt, frame = 0, 0
last_image = None
@C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
def environment(cmd, ptr):
    global fmt
    if cmd in (9,30,31):
        C.cast(ptr,C.POINTER(C.c_char_p))[0]=base
        return True
    if cmd == 10:
        fmt=C.cast(ptr,C.POINTER(C.c_int))[0]
        return True
    if cmd == 16:
        vars = C.cast(ptr, C.POINTER(Variable))
        for i in range(512):
            if not vars[i].key: break
            if vars[i].key in options: print(vars[i].key, vars[i].value, flush=True)
        return True
    if cmd == 15:
        var=C.cast(ptr,C.POINTER(Variable)).contents
        if var.key in options:
            var.value=options[var.key]
            return True
        return False
    if cmd in (17,51):
        C.cast(ptr,C.POINTER(C.c_bool))[0]=False
        return True
    if cmd == 52:
        C.cast(ptr,C.POINTER(C.c_uint))[0]=0
        return True
    return False
@C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
def video(ptr,w,h,pitch):
    global last_image
    if ptr and ptr != C.c_void_p(-1).value:
        if fmt==1:
            last_image=Image.frombytes('RGB',(w,h),C.string_at(ptr,pitch*h),'raw','BGRX',pitch,1)
        elif fmt==2:
            last_image=Image.frombytes('RGB',(w,h),C.string_at(ptr,pitch*h),'raw','BGR;16',pitch,1)
@C.CFUNCTYPE(None,C.c_int16,C.c_int16)
def audio(l,r):
    pass
@C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
def audio_batch(ptr,n):
    return n
@C.CFUNCTYPE(None)
def input_poll():
    pass
@C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
def input_state(port,device,index,button):
    return int(port==0 and device==1 and button==buttons.get(frame))
for name,cb in [('environment',environment),('video_refresh',video),('audio_sample',audio),
                ('audio_sample_batch',audio_batch),('input_poll',input_poll),('input_state',input_state)]:
    getattr(core,'retro_set_'+name)(cb)
core.retro_init()
path = str(Path(sys.argv[1]).resolve()).encode()
if not core.retro_load_game(C.byref(Game(path,None,0,None))):
    raise SystemExit('Azahar could not load the 3DSX')
for frame in range(int(sys.argv[2])):
    core.retro_run()
    if frame % 100 == 0:
        print('frame',frame,flush=True)
    if (frame in (179,350,479,699) or (frame > 1000 and frame % 800 == 0)) and last_image:
        last_image.save(output / f'frame-{frame}.png')
if last_image:
    last_image.save(output / 'screen.png')
core.retro_unload_game()
core.retro_deinit()
