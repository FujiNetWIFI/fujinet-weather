; Boot Weather: CONFIG comes up from the card, opens the SD folder (the
; disk was imported there), mounts the disk in drive A read-only, and ESC
; boots it through the card's floppy (fujinet-rss-ticker's emu/osic1p/boot.inc).
wait "HOST SLOTS" 60
sleep 1
type \r
wait "WEATHER.65D" 30
sleep 1
; past the FujiNet folder (the appkeys) and the header line to the disk
type D
sleep 1
type D
sleep 1
type \r
wait "RET R/O W R/W" 20
sleep 1
type \r
wait "ESC BACK TO THE HOSTS" 20
sleep 1
key ESC 0.3
wait "HOST SLOTS" 20
sleep 1
key ESC 0.3
