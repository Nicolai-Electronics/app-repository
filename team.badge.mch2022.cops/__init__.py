import time
import display
# import buttons

while True:
    display.drawFill(0xFF0000)
    display.flush()
    time.sleep_ms(200)
    display.drawFill(0x0000FF)
    display.flush()
    time.sleep_ms(200)
    # if buttons.value(buttons.START):
    #     quit()