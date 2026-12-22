import sys
b = open('cover_worker.bin', 'rb').read()
print(' '.join('{:02x}'.format(x) for x in b))
print(len(b))
