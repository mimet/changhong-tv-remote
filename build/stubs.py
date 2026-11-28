import re,subprocess,sys
syms={'c':'memset memcpy strlen snprintf strncmp malloc free usleep open read write close pipe fcntl __errno clock_gettime pthread_create pthread_detach pthread_mutex_lock pthread_mutex_unlock socket bind connect setsockopt getsockopt sendto recvfrom send recv poll getifaddrs freeifaddrs',
'android':'ALooper_forThread ALooper_addFd ALooper_removeFd AInputQueue_attachLooper AInputQueue_detachLooper AInputQueue_getEvent AInputQueue_preDispatchEvent AInputQueue_finishEvent AInputEvent_getType AMotionEvent_getAction AMotionEvent_getX AMotionEvent_getY AKeyEvent_getAction AKeyEvent_getKeyCode AKeyEvent_getRepeatCount ANativeWindow_setBuffersGeometry ANativeWindow_lock ANativeWindow_unlockAndPost ANativeWindow_getWidth ANativeWindow_getHeight ANativeActivity_finish',
'log':'__android_log_print'}
for lib,s in syms.items():
    open('stub_%s.c'%lib,'w').write(''.join('void %s(void){}\n'%x for x in s.split()))
    subprocess.check_call(['clang','--target=aarch64-linux-android29','-nostdlib','-shared','-fuse-ld=lld','-Wl,-soname,lib%s.so'%lib,'-o','lib%s.so'%lib,'stub_%s.c'%lib])
