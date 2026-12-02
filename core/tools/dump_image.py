"""dump_image.py <game.dll> <out>: game.dll as Windows maps it (sections at their RVAs), for test_resolve; prints the image base"""
import sys, pefile
pe = pefile.PE(sys.argv[1], fast_load=True)
open(sys.argv[2], 'wb').write(pe.get_memory_mapped_image())
print(hex(pe.OPTIONAL_HEADER.ImageBase))
