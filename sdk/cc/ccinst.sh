# Install cc, the C compiler, from the boot disc. As root:
#     mount /media/fd0
#     sh /media/fd0/ccinst.sh
# The files go to the RAM file system, so this is needed after every boot.
mkdir /usr/lib
mkdir /usr/include
cp /media/fd0/cc /usr/bin/cc
cp /media/fd0/cc1 /usr/bin/cc1
cp /media/fd0/cc2 /usr/bin/cc2
chmod 755 /usr/bin/cc /usr/bin/cc1 /usr/bin/cc2
cp /media/fd0/libc.lib /usr/lib/libc.lib
cp /media/fd0/stdio.h /usr/include/stdio.h
cp /media/fd0/string.h /usr/include/string.h
cp /media/fd0/stdlib.h /usr/include/stdlib.h
cp /media/fd0/unistd.h /usr/include/unistd.h
cp /media/fd0/fcntl.h /usr/include/fcntl.h
cp /media/fd0/errno.h /usr/include/errno.h
cp /media/fd0/iostream /usr/include/iostream
chmod 644 /usr/lib/libc.lib /usr/include/stdio.h /usr/include/string.h /usr/include/stdlib.h
chmod 644 /usr/include/unistd.h /usr/include/fcntl.h /usr/include/errno.h /usr/include/iostream
echo cc is installed: cc file.c
exit
