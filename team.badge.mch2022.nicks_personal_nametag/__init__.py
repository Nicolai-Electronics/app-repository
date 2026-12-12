import display
scale = 2.5
display.scale(scale, scale)

display.drawFill(0x000000) # Fill the screen with black
display.drawRect(28, 30, 78, 30, True, 0xFFD500)
display.drawText(32, 32, "NICK", 0x000000, "ocra22")
display.flush()