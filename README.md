# Audi CD Changer Emulator (Symphony II)

Arduino-based CD changer emulator for Audi Symphony 2 head units. It lets you feed audio from a Bluetooth module (or any other line-level source) into the factory radio through the CD changer connector, without actually installing a changer in the trunk.

The radio sees a valid VAG CDC bus (the same Panasonic CDC protocol used across Concert/Symphony/Chorus units), thinks a changer is connected and playing, shows the track time on the display, and opens up the audio input. Prev/next presses on the head unit get forwarded to the Bluetooth module as button presses so you can skip tracks from the stock controls.

It's built around the standard VAG CDC bus: DATA IN/DATA OUT/CLOCK, with an 8-byte status frame sent from the emulator every ~50ms and 4-byte commands coming back from the radio whenever a button is pressed.

## What it does

Full handshake on power-up / when switching to CD mode, CD1 and track number on the display along with a running mins:secs counter, and handling for play/pause, next/prev track, next/prev CD. Prev and next also get mirrored out to two GPIO pins so a Bluetooth module's buttons can be triggered directly.

## Hardware

- Arduino Uno/Nano or anything ATmega328-based with SPI + external interrupt support
- A Bluetooth audio module with prev/next buttons that work by pulling a pin to GND
- A changer connector/harness to tap into the radio's external CD changer port

Just needs the Arduino IDE and the built-in SPI library, nothing else.

## Wiring

DATA_IN_PIN (8) goes to the radio's DATA OUT line and is used as the interrupt input for receiving commands. SPI MOSI goes to the radio's DATA IN, and SPI SCK to the radio's CLOCK. PREV_PIN (6) and NEXT_PIN (7) go to the Bluetooth module's button inputs — pulling them low simulates a press.

Keep in mind the radio's DATA OUT line and the Bluetooth module's audio output are two completely separate things. This board only handles the control/status protocol; audio goes straight from the BT module's line-out to the changer connector's audio pins.

## Flashing it

Open the .ino in Arduino IDE, pick your board and port, upload. Then wire everything up, power it on, and switch the head unit over to CD/CD changer input like you normally would.

## How the protocol actually works

Two things happen on the bus. The emulator sends the radio a status frame (frame, cd, track, min, sec, mode, frame, frame) roughly every 50ms — this is what keeps the display updated and, more importantly, what keeps the audio input open. If this stops or the frame isn't shaped right, the radio can fall back to just showing a display without actually passing audio through.

The radio sends back 4-byte commands (play/pause, next, prev, etc) encoded with RC5-like timing, which get decoded through an interrupt on DATA_IN_PIN.

On power-up the radio expects a proper handshake sequence — going from a "loading" state to "ready/playing" — before it'll trust the changer enough to open the audio path. Skipping straight to a "playing" frame without that sequence is often what causes the display to work fine while audio stays muted.

## Things that can still trip you up

Some Symphony II BOSE units route changer audio through a separate BOSE amp rather than straight into the head unit, so if audio still isn't coming through after getting the protocol right, it might be a wiring issue rather than a protocol one. A few head units also won't recognize an external changer at all until it's been coded in via VCDS/VAG-COM, regardless of how correct the protocol is. And since time is stored as BCD, minutes are capped at 99 — past that it just wraps back to zero, which doesn't really matter in practice.

