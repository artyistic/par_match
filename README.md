https://images-assets.nasa.gov/image/KSC-20251016-PH-JBS01_0083/KSC-20251016-PH-JBS01_0083~large.jpg
artemis.jpg

ffmpeg -i imgs/raw/artemis.jpg -vf format=gray imgs/grey/artemis.jpg

./build-release/checker -impl par -procs 1 -warmup 3 -n 20
./build-release/checker -impl seq -warmup 1 -n 20
./build-release/sanity