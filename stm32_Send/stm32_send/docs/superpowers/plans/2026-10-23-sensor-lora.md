# Sensor OLED LoRa ACK Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox syntax for tracking.

**Goal:** Read DHT11, display temperature/humidity, transmit with SX1262 and show success only after a matching receiver ACK.

**Architecture:** Portable C protocol/session code owns framing and retry decisions. HAL DHT11/OLED drivers and the official Semtech SX126x driver with STM32 HAL adaptation feed a cooperative application state machine. CubeMX USER CODE hooks invoke the application.

**Tech Stack:** C99, STM32CubeF1 HAL, Keil ARMCC5, Semtech SX126x driver, host C tests.

**Spec:** ../../2026-10-23-sensor-lora-design.md (approved by user).

## Global Constraints

- DHT11 PA1, OLED PB8/PB9; no other peripherals on PB2-PB9.
- LoRa DIO1 PB10, RXEN PB11; module DIO2 wired to TXEN.
- 915MHz/SF7/BW125kHz/CR4/5; explicit header, CRC on, standard IQ, private sync word 0x1424, 14dBm.
- 2-second sampling; 1500ms ACK window; at most 3 attempts per transaction.
- 16-byte little-endian frame with CRC16-CCITT-FALSE; ACK must echo the active node, sequence and sample.
- Only matching ACK is success. No receiver firmware is assumed present.

## Review Focus

- Corrupted/stale/mismatched ACK must not cause success.
- MCU tick wrap must not break timeouts or retry limits.
- Disconnected DHT11/OLED/radio must have bounded waits and recover.
- Sensor refresh must not mutate an in-flight retransmission.
- CubeMX regeneration must preserve hooks and include all user sources in Keil.

## Task 1: Protocol and transaction state

- [x] Write and run failing host C tests for CRC vector 123456789=0x29B1, known frame, bad length/type/version/CRC, wrong node/sequence/value ACK, no success on TxDone, three-attempt exhaustion and tick wrap.
- [x] Implement `telemetry_protocol.[ch]` for 16-byte encoding/decoding and ACK matching; `ack_session.[ch]` for states and timeout/retry transitions, independent of HAL.
- [x] Run host tests green.

## Task 2: Hardware drivers and CubeMX configuration

- [x] Add RXEN PB11 output low to .ioc and regenerate.
- [x] Add TIM2 microsecond time base, bounded DHT11 read/checksum, and HAL software-I2C OLED driver using supplied font with ACK checking and no full-frame framebuffer.
- [x] Vendor official SX126x source/header/register definitions with license; add HAL SPI adapter with NSS/BUSY timeouts and RXEN switching.
- [x] Configure/reset/probe radio, LoRa parameters, IRQ handling, TX and RX packet reads. Use polling plus IRQ notification so missed interrupt edges cannot hang a transaction.

## Task 3: Application integration

- [x] Implement `app.[ch]`: sample, show data/status, build a snapshot transaction, wait for TxDone then ACK, retry, show terminal success/error, recover radio.
- [x] Wire `App_Init`, `App_Process`, EXTI notification in USER CODE sections; add user C files to Keil and reproducible regeneration script.
- [x] Add tests for sensor failure, display/status formatting, packet ownership and transaction/radio failure paths where host simulation permits.

## Task 4: Verification and delivery

- [x] Run all host tests, Keil clean build, check source paths and Flash/RAM size.
- [x] Review success transitions and all timeout/error paths; correct issues and rerun affected checks.
- [x] Update README and ACK protocol/example frames; state additional RXEN/DIO2-TXEN wiring and end-to-end hardware validation limits.

No Git repository is configured in this workspace; preserve artifacts in place without Git commits.
