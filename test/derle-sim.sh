#!/bin/bash
# Cihaz yazilimini bilgisayarda calisacak sekilde derler. ARDUINOJSON: ArduinoJson kutuphanesinin src klasoru
cd "$(dirname "$0")/.." && for k in alici verici; do
  g++ -std=gnu++20 -O1 -g -w -fsanitize=address,undefined -DSIM_ANA -Itest/sim -I$k -I"${ARDUINOJSON:-/home/claude/ard/user/libraries/ArduinoJson/src}" -include Arduino.h -x c++ $k/$k.ino -o /tmp/sim_$k -lpthread || exit 1
done
