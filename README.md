# BLE to USB Keyboard

## Use smart device as a keyboard with Flipper Zero

A barebones Flipper Zero app which transfers the input from your smart device via Bluetooth to a target connected by a USB cable. Made almost entirely with Claude.

## How to use

1. Download the ble_to_usb_kb directory
2. Follow the [guide](https://flipper.wiki/tutorials/beginner_guide_fw/guide/#beginners-guide-to-building-firmware-flipper-zero-applications) for building an .fap on Flipper Zero Wiki if you're unfamiliar with the process
3. Copy the resulting .fap file to your Flipper Zero's SD card
4. Launch an app on your Flipper Zero, connect the cable from Flipper to your target device
5. Open [this link](https://hel-9000.github.io/fz-ble-2-usb-ai/) on your smart device in a browser with BLE support. I used [Bluefy](https://bluefy.app/)
6. Connect to your Flipper's Bluetooth via web interface

## Future plans

This was a simple project realised with Claude and made for personal use with PowKiddy RGB30 for pico-8 carts debugging.
I've skimmed through the code and lightly modified it, but it's mostly written by AI. Tested with iPad and Flipper Zero running official firmware v.1.5.1.
I'm planning to add a proper icon for the app and polish the interface a bit, but my familiarity with C is extremely limited and the app does what it was intended for, so don't expect much.

## Licese

[MIT](LICENSE)
