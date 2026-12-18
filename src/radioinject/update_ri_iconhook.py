b = open('icon.bin','rb').read()
h = b.hex()
with open('../ri_iconhook.h','w') as f:
    f.write('/* icon hook (runs/radioinject/icon.c, build_icon.sh): %d B at RVA 0x8F6AE70 (hook + texture helper thread) */\n' % len(b))
    f.write('#define RI_ICONHOOK_LEN %d\n' % len(b))
    f.write('static const char RI_ICONHOOK_HEX[] = "%s";\n' % h)
print('Updated ri_iconhook.h')
