/**
 * Audi CD Changer Emulator for Audi Symphony 2
 * VAG CDC protocol (Panasonic CDC), handshake & 50ms refresh rate.
**/
#include <SPI.h>

#define DATA_IN_PIN 8
#define PREV_PIN 6
#define NEXT_PIN 7

#define BT_KEY_PRESS_DURATION 150

#define LEADER_TIME_HIGH      9000
#define LEADER_TIME_LOW       4500
#define ZERO_TIME_LOW         562
#define MIN_LOW_TIME_FOR_ONE  843

#define RADIO_CMD_PREFIX1 0x53
#define RADIO_CMD_PREFIX2 0x2C

#define RADIO_CMD_TURN_ON     0xE4
#define RADIO_CMD_TURN_OFF    0x10
#define RADIO_CMD_PREV        0x78
#define RADIO_CMD_NEXT        0xF8
#define RADIO_CMD_PREV_CD     0x18
#define RADIO_CMD_NEXT_CD     0x38

#define SPI_TX_BYTE_DELAY 874   // It was 800; the reference value is ~874 µs.

#define FRAME_HEADER_IDLE   0x74
#define FRAME_HEADER_NORMAL 0x34
#define FRAME_TAIL_CONST1   0xCF   //constant, NOT "audio unmuting flag"
#define FRAME_TAIL_CONST2   0x3C

#define CD_LOADING   0xFF   // Store is loading / No disk selected
#define CD1_READY    0xBE   // CD1 on

#define MODE_PLAY  0xFF     // the only valid value is "playback"
#define MODE_SHFFL 0x55
#define MODE_SCAN  0x00

unsigned long last_package_send_time = 0;
unsigned long last_edge_time = micros();
unsigned long time_high = 0;
int8_t pulse_number = -1;

volatile uint8_t rx_data[32];
volatile bool rx_data_ready = false;

bool playing = true;

unsigned long next_key_up_millis = millis();
unsigned long prev_key_up_millis = millis();

unsigned long last_second_millis = 0;
uint8_t play_mins = 0;
uint8_t play_secs = 0;

void spi_tx(uint8_t f1, uint8_t cd_num, uint8_t track_num, uint8_t mins, uint8_t secs, uint8_t mode, uint8_t f2, uint8_t f3) {
  SPI.transfer(f1);
  delayMicroseconds(SPI_TX_BYTE_DELAY);
  SPI.transfer(cd_num);
  delayMicroseconds(SPI_TX_BYTE_DELAY);
  SPI.transfer(track_num);
  delayMicroseconds(SPI_TX_BYTE_DELAY);
  SPI.transfer(mins);
  delayMicroseconds(SPI_TX_BYTE_DELAY);
  SPI.transfer(secs);
  delayMicroseconds(SPI_TX_BYTE_DELAY);
  SPI.transfer(mode);
  delayMicroseconds(SPI_TX_BYTE_DELAY);
  SPI.transfer(f2);
  delayMicroseconds(SPI_TX_BYTE_DELAY);
  SPI.transfer(f3);
  delayMicroseconds(SPI_TX_BYTE_DELAY);

  last_package_send_time = millis();
}

// Handshake: idle -> idle -> play
void send_init_handshake() {
  spi_tx(FRAME_HEADER_IDLE, CD1_READY, 0xFE, 0xFF, 0xFF, 0xFF, 0x8F, 0x7C);
  delay(10);

  spi_tx(FRAME_HEADER_NORMAL, CD_LOADING, 0xFE, 0xFE, 0xFE, MODE_PLAY, 0xFA, FRAME_TAIL_CONST2);
  delay(100);

  spi_tx(FRAME_HEADER_IDLE, CD1_READY, 0xFE, 0xFF, 0xFF, 0xFF, 0x8F, 0x7C);
  delay(10);

  play_secs = 0;
  play_mins = 0;
  last_second_millis = millis();
  playing = true;
}

void setup() {
  Serial.begin(115200);

  pinMode(NEXT_PIN, OUTPUT);
  pinMode(PREV_PIN, OUTPUT);
  digitalWrite(NEXT_PIN, HIGH);
  digitalWrite(PREV_PIN, HIGH);

  pinMode(DATA_IN_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(DATA_IN_PIN), on_data_in_level_changed, CHANGE);

  SPI.begin();
  SPI.setBitOrder(MSBFIRST);
  SPI.setDataMode(SPI_MODE1);
  SPI.setClockDivider(SPI_CLOCK_DIV128);

  send_init_handshake();
}

void on_data_in_level_changed() {
  const unsigned long edge_time = micros();

  if (digitalRead(DATA_IN_PIN) == LOW) {
    time_high = edge_time - last_edge_time;
  } else {
    const unsigned long time_low = edge_time - last_edge_time;

    if (pulse_number == -1) {
      if ((time_high > LEADER_TIME_HIGH - 1000) && (time_low > LEADER_TIME_LOW - 500)) {
        pulse_number = 0;
        rx_data_ready = false;
      }
    } else if (pulse_number < 32) {
      rx_data[pulse_number++] = time_low > MIN_LOW_TIME_FOR_ONE;
      if (pulse_number == 32) {
        rx_data_ready = true;
      }
    } else if (pulse_number == 32) {
      pulse_number = -1;
    }
  }
  last_edge_time = edge_time;
}

uint8_t getRxCommand() {
  if (rx_data_ready) {
    uint8_t rx_bytes[] = {0, 0, 0, 0};
    for (int i = 0; i < 32; i++) {
      if (rx_data[i]) {
        rx_bytes[i >> 3] |= 128 >> (i & 7);
      }
    }
    rx_data_ready = false;

    if ((rx_bytes[0] == RADIO_CMD_PREFIX1) && (rx_bytes[1] == RADIO_CMD_PREFIX2) &&
      ((rx_bytes[2] + rx_bytes[3]) == 0xFF)) {
      return rx_bytes[2];
    }
  }
  return 0;
}

uint8_t get_inverted_bcd(uint8_t value) {
  uint8_t tens = value / 10;
  uint8_t units = value % 10;
  uint8_t bcd = (tens << 4) | units;
  return ~bcd;
}

void loop() {
  const unsigned long now = millis();

  if (playing) {
    if (now - last_second_millis >= 1000) {
      last_second_millis = now;
      play_secs++;
      if (play_secs > 59) {
        play_secs = 0;
        play_mins++;
        if (play_mins > 99) play_mins = 0;
      }
    }
  }

  if (now - last_package_send_time >= 50) {
    if (playing) {
      uint8_t tx_mins = get_inverted_bcd(play_mins);
      uint8_t tx_secs = get_inverted_bcd(play_secs);

      spi_tx(FRAME_HEADER_NORMAL, CD1_READY, 0xFE, tx_mins, tx_secs, MODE_PLAY, FRAME_TAIL_CONST1, FRAME_TAIL_CONST2);
    } else {
      spi_tx(FRAME_HEADER_IDLE, CD1_READY, 0xFE, 0xFF, 0xFF, 0xFF, 0x8F, 0x7C);
    }
  }

  const uint8_t cmd = getRxCommand();
  switch (cmd) {
    case 0:
      break;

    case RADIO_CMD_TURN_OFF:
      playing = false;
      break;

    case RADIO_CMD_TURN_ON:
      send_init_handshake();
      break;

    case RADIO_CMD_PREV:
    case RADIO_CMD_PREV_CD:
      digitalWrite(PREV_PIN, LOW);
      prev_key_up_millis = now + BT_KEY_PRESS_DURATION;
      play_secs = 0;
      play_mins = 0;
      break;

    case RADIO_CMD_NEXT:
    case RADIO_CMD_NEXT_CD:
      digitalWrite(NEXT_PIN, LOW);
      next_key_up_millis = now + BT_KEY_PRESS_DURATION;
      play_secs = 0;
      play_mins = 0;
      break;

    default:
      break;
  }

  if (now >= prev_key_up_millis && digitalRead(PREV_PIN) == LOW) {
    digitalWrite(PREV_PIN, HIGH);
  }
  if (now >= next_key_up_millis && digitalRead(NEXT_PIN) == LOW) {
    digitalWrite(NEXT_PIN, HIGH);
  }
}