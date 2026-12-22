# MQTT API Reference

Hint: work in progress

In this fork `device_hostname` is the ESP serial: the last 4 hex digits of its MAC (e.g. `2AAB`), shown at the top of the web page. Each controller gets its own topics, so several can share one broker.

## Endpoint to check in

hunter/device_hostname/checkIn --> will publish online/rebooted/reconnected/Dead Somewhere

## Endpoint to check the result

hunter/device_hostname/result --> will publish the same result json as the [rest api](/hunter-wifi/pages/api.md)

## Endpoint to start and stop a zone

hunter/device_hostname/zone/XXX --> commands the zone with json payload to be published by the user ( {"action": "start","time": 1} -- {"action": "stop"} ). `time` must be a number (1-240 minutes): a quoted "1" is ignored by the firmware.

## Endpoint to start a program

hunter/device_hostname/program/XXX --> commands the zone with json payload to be published by the user ( {"action": "start"} )
