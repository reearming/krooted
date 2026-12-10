# root solution

i just can't run Nura (postmarketOS) as daily driver on my phone, so i will make android closer to desktop Linux

KProbes and LKM are not supported now, i don't have a GKI device, use manual integration

APM, KPM, SUSFS and everything else but root itself are not supported now


if you keep something that no one but you should be able to read on your phone, you better to look for KernelSU or APatch or Magisk

| kernel | notes |
|--------|-------|
| 5.10+  | no support now |
| 4.19+  | also no support now |
| 4.14-  | at least it works with 4.14 |

tested only with Linux 4.14 on xiaomi-vayu running LineageOS 23.2


# Installation
first, you should build kernel with manual hooks (see builtin branch)

next you need to build su and krooted manager using android ndk

there's a bunch of ways to make su work without interactive shell (as most apps don't have it)

to know which way will be suitable for you, run
```
mount | grep "on / type"
```
if you see something like
```
/dev/... on / type erofs (...)
```
then you should rebuild super partition to make it ext4 without shared_blocks or use systemless method

if you see ext4, run (replace /path/to/root/partition with actual path from previous step output)
```
tune2fs -l /path/to/root/partition | grep -i "Filesystem features"
```
if you see shared_blocks there, then you should rebuild super partition without shared_blocks or use systemless method

## clean way, if you can remount / rw
place su in /system/bin (or any directory from PATH)

add .rc service to run su --daemon as root in /system/etc/init

for example /system/etc/init/krd.rc (if you've placed su not in /system/bin, change /system/bin/su to actual path to su)
```rc
service krd /system/bin/su --daemon
    class main
    user root
    group root
    seclabel u:r:init:s0

on property:sys.boot_completed=1
    start krd
```
then chmod 644 and chown root:root

## systemless (untested)
you should unpack ramdisk (could be found in boot.img on older devices (often android 12- non-GKI devices) or init_boot.img on modern devices (often android 13+ GKI devices))

place su in any directory there

add an .rc service, in ramdisk services are often located in /system/etc/init, /vendor/etc/init/ or /, place it where it works

if you created a directory in some cases it will remain after mounting actual /

if yes, you can mount your directory as overlay to a directory from PATH (like /system/bin)

if not, you should mount tmpfs in a directory, copy su from ramdisk there and mount it as overlay to a directory from PATH
 
repack ramdisk with the same compression method

repack boot.img or init_boot.img

flash it using fastboot or dd


