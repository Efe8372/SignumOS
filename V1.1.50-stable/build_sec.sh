dd if=/dev/zero of=build/SignumOS_SECDISK.img bs=1M count=5

mkfs.fat -F 16 -n TKOSDATA -S 512 --offset=2048 build/SignumOS_SECDISK.img 18432

mcopy -i build/SignumOS_SECDISK.img@@1M prog/ELVESBOX.TKX ::ELVESBOX.TKX

mcopy -i build/SignumOS_SECDISK.img@@1M prog/CALC.TKX ::CALC.TKX

mcopy -i build/SignumOS_SECDISK.img@@1M prog/CLOCK.TKX ::CLOCK.TKX

mcopy -i build/SignumOS_SECDISK.img@@1M prog/EDITOR.TKX ::EDITOR.TKX
