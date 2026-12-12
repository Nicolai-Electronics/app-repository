import display
import random
import buttons
import mch22


def reboot(pressed):
    if pressed:
        mch22.exit_python()


buttons.attach(buttons.BTN_START, reboot)

logo = None
try:
    logo = open('133713pwnies.png', 'rb').read()
except OSError:
    for root in ['/flash', '/sd', '/sdcard', '']:
        try:
            logo = open(root + '/apps/python/133713pwnies/133713pwnies.png', 'rb').read()
            break
        except OSError:
            continue
    else:
        print(__file__)
        import os
        print(os.getcwd())
        raise ValueError('i no haz logo')

display.drawPng(0, 0, logo)
display.flush()
