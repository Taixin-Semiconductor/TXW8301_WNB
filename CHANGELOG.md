# Changelog

English | [简体中文](CHANGELOG.zh.md)

This changelog covers the WNB SDK, which builds wireless bridge firmware and bridge plus serial transparent-transmission firmware.

## 2026-11-24 — SVN revision 47054

1. Fixed a pairing issue introduced in revision 46963.

## 2026-11-17 — SVN revision 46963

1. Added CRC checking to improve OTA reliability.
2. Improved reconnection stability.
3. Fixed STA disconnection notifications.
4. Changed the RTC from 32-bit to 64-bit and improved timekeeping accuracy; the Linux driver must be upgraded alongside the firmware.
5. Increased the RSSI update frequency.
6. Added an interface to query `superpwr`; the Linux driver must be upgraded alongside the firmware.
7. Added a 5 mA AP low-power mode.
8. Fixed watchdog period configuration.

## 2026-07-24 — SVN revision 43933

1. Fixed frequency switching support in relay mode.
2. Added `sysfcg` parameter-region support for multiple custom parameter regions.
3. Added support for scan mode 2.
4. Set `tx_mcs_min=2` for 1 MHz operation to avoid requiring an MTU change.

## 2026-04-24 — SVN revision 42011

1. Added network bridge and transparent serial transmission support.
2. Added `AT+SET_WMM` support to facilitate testing different EDCA parameters; settings made on the AP can be synchronized to the STA.
3. Added error checking when setting a 900PNR module to 866 MHz.
4. Added 32-bit address access for SPI NOR flash.
5. Added support for changing the dual-antenna control pins.
6. Fixed abnormal routing table information.
7. Fixed an issue where OTA required two attempts to succeed.

## 2026-03-05 — SVN revision 40938

1. In AP mode, multicast packets are converted to unicast when only one STA is connected.
2. During WNB initialization, DHCPD starts only in AP mode, avoiding a conflict when connected to a router.
3. Fixed the RSSI indicator not lighting during connection.
4. Fixed a communication failure caused by network changes conflicting with the original route.

## 2026-01-06 — SVN revision 39777

1. Added frequency-setting validation based on the module type.
2. Fixed the transmit power being incorrect briefly after `rf-reboot`.
3. Changed invalid frequency handling to run `rf-reboot` immediately, preventing disconnection.
