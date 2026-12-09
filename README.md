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

you will need to run su --daemon as root to grant root permission for non-interactive environments
