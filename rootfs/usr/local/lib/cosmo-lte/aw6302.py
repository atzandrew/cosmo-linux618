#!/usr/bin/env python3
"""AW6302 SIM switch of the Cosmo Communicator (SIM2 lines: card slot 2 or the
eSIM chip), driven by bit-banged SPI mode 0, MSB first, one byte per chip
select, as the stock 4.4 driver does (drivers/input/fingerprint/aw6302_driver/
cf_ctl.c, test_for_aw6302). SPI2 pins: CSB GPIO0, MO GPIO1, CLK GPIO2.

  aw6302.py card1 | card2 | off
"""
import sys, time
import gpiod
from gpiod.line import Direction, Value

CS, MOSI, CLK = 0, 1, 2
SEQ = {
    "card1": [0x48, 0x60, None, 0x64, 0x00, 0x29, 0x49],
    "card2": [0x44, 0x60, None, 0x68, 0x00, 0x26, 0x46],
    "off":   [0x60],
}
V = {0: Value.INACTIVE, 1: Value.ACTIVE}

def main():
    seq = SEQ[sys.argv[1]]
    cfg = {CS: gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.ACTIVE),
           MOSI: gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.INACTIVE),
           CLK: gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.INACTIVE)}
    with gpiod.request_lines("/dev/gpiochip0", consumer="aw6302", config=cfg) as r:
        time.sleep(0.002)
        for b in seq:
            if b is None:
                time.sleep(0.002)
                continue
            r.set_value(CS, V[0]); time.sleep(0.0002)
            for i in range(7, -1, -1):
                r.set_value(MOSI, V[(b >> i) & 1]); time.sleep(0.0001)
                r.set_value(CLK, V[1]); time.sleep(0.0001)
                r.set_value(CLK, V[0]); time.sleep(0.0001)
            r.set_value(CS, V[1]); time.sleep(0.0005)
    print("sent", sys.argv[1], " ".join("%02x" % b for b in seq if b is not None))

main()
