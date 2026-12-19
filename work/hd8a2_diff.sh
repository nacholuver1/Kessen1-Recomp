cd /e/Kessen/k1proj
for f in app/settings.h app/settings.cpp app/main.cpp app/launcher.cpp CMakeLists.txt recomplauncher.json work/check_manifest.py; do diff -u --strip-trailing-cr work/backup-8a2/$f $f; done
for f in app/hd_pictures.h app/hd_pictures.cpp app/hd_pictures_list.h; do echo "=== new file $f"; cat $f; done
