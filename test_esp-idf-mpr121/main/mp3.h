#ifndef _MP3_H_
#define _MP3_H_

/* CMD指令集 */
//直接发送给MP3模块的指令，无需模块返回参数
#define MP3_NEXT_SONG          0x01   /* 下一曲 */
#define MP3_PREV_SONG          0x02   /* 上一曲 */
#define MP3_PLAY_SPEC_NUM      0x03   /* 指定曲目(NUM) */
#define MP3_VOLUME_UP          0x04   /* 音量+ */
#define MP3_VOLUME_DOWN        0x05   /* 音量- */
#define MP3_SET_VOLUME         0x06   /* 指定音量 */
#define MP3_SET_EQ             0x07   /* 指定EQ(0/1/2/3/4/5) */
#define MP3_SINGLE_LOOP        0x08   /* 单曲循环/指定曲目播放 */
#define MP3_SPECIFY_DEVICE     0x09   /* 指定播放设备1/2/3/4/5 */
#define MP3_ENTER_SLEEP        0x0A   /* 进入睡眠---低功耗 */
#define MP3_RESERVED           0x0B   /* 保留 */
#define MP3_RESET              0x0C   /* 模块复位 */
#define MP3_PLAY               0x0D   /* 播放 */
#define MP3_PAUSE              0x0E   /* 暂停 */
#define MP3_PLAY_FOLDER        0x0F   /* 指定文件夹播放 */
#define MP3_MINE_SETTING       0x10   /* 矿音设置（无） */
#define MP3_LOOP_ALL           0x11   /* 全部循环播放 */
#define MP3_PLAY_MP3_NUM       0x12   /* 指定MP3文件曲目标号 */
#define MP3_INSERT_AD          0x13   /* 插播广告 */
#define MP3_SUPPORT_15FOLDER   0x14   /* 支持15个文件夹 */
#define MP3_STOP_BGPLAY        0x15   /* 停止播放、播放背景 */
#define MP3_MUTE               0x16   /* 静音/停止播放 */
#define MP3_LOOP_FOLDER        0x17   /* 指定文件夹循环播放 */
#define MP3_RANDOM_PLAY        0x18   /* 随机播放 */
#define MP3_REPEAT_PLAY        0x19   /* 循环播放 */
#define MP3_DAC_CTRL           0x1A   /* 开启和关闭DAC */


/* 查询指令集 - 需要模块返回参数 */
#define MP3_STAY_1              0x3C   /* STAY */
#define MP3_STAY_2              0x3D   /* STAY */
#define MP3_SEND                0x3E   /* SEND */
#define MP3_SEND_INIT_PARAM     0x3F   /* 发送初始化参数 */
#define MP3_RETURN_ERROR        0x40   /* 返回错误，请求重发 */
#define MP3_ACK                 0x41   /* 应答 */
#define MP3_QUERY_STATUS        0x42   /* 查询当前状态 */
#define MP3_QUERY_VOLUME        0x43   /* 查询当前音量 */
#define MP3_QUERY_EQ            0x44   /* 查询当前EQ */
#define MP3_QUERY_PLAYMODE      0x45   /* 查询当前播放模式 */
#define MP3_QUERY_SW_VERSION    0x46   /* 查询当前软件版本 */
#define MP3_QUERY_UDISK_FILES   0x47   /* 查询UDISK的总文件数 */
#define MP3_QUERY_TF_FILES      0x48   /* 查询TF卡的总文件数 */
#define MP3_QUERY_FLASH_FILES   0x49   /* 查询FLASH的总文件数 */
#define MP3_KEEP                0x4A   /* 保留 */
#define MP3_QUERY_UDISK_CURSONG 0x4B   /* 查询UDISK的当前曲目 */
#define MP3_QUERY_TF_CURSONG    0x4C   /* 查询TF卡的当前曲目 */
#define MP3_QUERY_FLASH_CURSONG 0x4D   /* 查询FLASH的当前曲目 */
#define MP3_QUERY_FOLDER_TOTAL  0x4E   /* 查询文件夹里的文件总数 */
#define MP3_QUERY_ALL_FILES     0x4F   /* 查询总文件数 */

/* 协议常量 */
#define MP3_START_BYTE          0x7E   /* 起始位 */
#define MP3_VERSION             0xFF   /* 版本信息(默认0xFF) */
#define MP3_END_BYTE            0xEF   /* 结束位 */
#define MP3_FEEDBACK_NONE       0x00   /* 不需要反馈 */
#define MP3_FEEDBACK_NEED       0x01   /* 需要反馈 */

/* 函数声明 */
void mp3_send_cmd(uint8_t cmd);
void mp3_send_cmd_with_param(uint8_t cmd, uint8_t feedback, uint16_t param);

void uart1_init(void);
#endif

