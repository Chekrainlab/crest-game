"""Замер скорости в режиме игры: Scripts/fps.py запускается командой py внутри -game"""
import time, unreal
st = dict(t=time.time(), n=0, d=[])
def tick(dt):
    age = time.time() - st['t']
    if age > 20: st['d'].append(dt * 1000)
    if age > 35:
        d = sorted(st['d']); unreal.log('CRESTFPS frames %d median %.1f ms p95 %.1f ms' % (len(d), d[len(d)//2], d[int(len(d)*.95)]))
        unreal.unregister_slate_post_tick_callback(h); unreal.SystemLibrary.execute_console_command(None, 'quit')
h = unreal.register_slate_post_tick_callback(tick)
