这个目录里的文件会被 `pio run -t uploadfs` 烧进机器人的 LittleFS。

music/demo_8bit.wav 是一首 11 秒的演示曲，方便第一次测试喇叭。
以后传歌不用再 uploadfs，直接在手机网页的“音乐”里上传即可；
uploadfs 会清空机器人里已经上传的歌曲。
