#include "language-core/pinyin_engine.h"

#include <libime/pinyin/pinyindictionary.h>
#include <libime/pinyin/pinyinime.h>

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace modernime {
namespace {

struct Term {
    std::string_view text;
    std::string_view reading;
};

// A small built-in supplement to the distribution's sc.dict. Keep terms independent
// of any particular sentence so libime can combine them with surrounding words.
constexpr Term kTerms[] = {
    // Desktop
    {"显示服务器", "xian'shi'fu'wu'qi"},
    {"桌面会话", "zhuo'mian'hui'hua"},
    {"登录管理器", "deng'lu'guan'li'qi"},
    {"合成管理器", "he'cheng'guan'li'qi"},
    {"窗口管理器", "chuang'kou'guan'li'qi"},
    {"全局快捷键", "quan'ju'kuai'jie'jian"},
    {"分数缩放", "fen'shu'suo'fang"},
    {"高分屏", "gao'fen'ping"},
    {"系统托盘", "xi'tong'tuo'pan"},
    {"通知中心", "tong'zhi'zhong'xin"},
    {"文件管理器", "wen'jian'guan'li'qi"},
    {"默认应用", "mo'ren'ying'yong"},
    {"软件仓库", "ruan'jian'cang'ku"},
    {"滚动发行版", "gun'dong'fa'xing'ban"},
    {"剪贴板历史", "jian'tie'ban'li'shi"},
    // Input methods
    {"输入法框架", "shu'ru'fa'kuang'jia"},
    {"输入上下文", "shu'ru'shang'xia'wen"},
    {"候选词列表", "hou'xuan'ci'lie'biao"},
    {"用户词库", "yong'hu'ci'ku"},
    {"系统词库", "xi'tong'ci'ku"},
    {"自定义短语", "zi'ding'yi'duan'yu"},
    {"简繁转换", "jian'fan'zhuan'huan"},
    {"标点模式", "biao'dian'mo'shi"},
    {"模糊音", "mo'hu'yin"},
    {"全拼方案", "quan'pin'fang'an"},
    {"双拼方案", "shuang'pin'fang'an"},
    {"词频调整", "ci'pin'tiao'zheng"},
    {"预编辑文本", "yu'bian'ji'wen'ben"},
    {"上屏文本", "shang'ping'wen'ben"},
    {"候选排序", "hou'xuan'pai'xu"},
    // System interfaces
    {"环境变量", "huan'jing'bian'liang"},
    {"配置文件", "pei'zhi'wen'jian"},
    {"字符编码", "zi'fu'bian'ma"},
    {"动态链接库", "dong'tai'lian'jie'ku"},
    {"进程间通信", "jin'cheng'jian'tong'xin"},
    {"文件描述符", "wen'jian'miao'shu'fu"},
    {"文件锁", "wen'jian'suo"},
    {"套接字", "tao'jie'zi"},
    {"守护进程", "shou'hu'jin'cheng"},
    {"信号处理器", "xin'hao'chu'li'qi"},
    {"内核参数", "nei'he'can'shu"},
    {"内存映射", "nei'cun'ying'she"},
    {"虚拟文件系统", "xu'ni'wen'jian'xi'tong"},
    {"符号链接", "fu'hao'lian'jie"},
    {"设备驱动", "she'bei'qu'dong"},
    // Building and packaging
    {"依赖锁定", "yi'lai'suo'ding"},
    {"包管理器", "bao'guan'li'qi"},
    {"依赖冲突", "yi'lai'chong'tu"},
    {"可复现构建", "ke'fu'xian'gou'jian"},
    {"交叉编译", "jiao'cha'bian'yi"},
    {"增量编译", "zeng'liang'bian'yi"},
    {"构建缓存", "gou'jian'huan'cun"},
    {"构建产物", "gou'jian'chan'wu"},
    {"调试符号", "tiao'shi'fu'hao"},
    {"动态链接", "dong'tai'lian'jie"},
    {"源码包", "yuan'ma'bao"},
    {"安装包", "an'zhuang'bao"},
    {"预发布版本", "yu'fa'bu'ban'ben"},
    {"语义化版本", "yu'yi'hua'ban'ben"},
    {"持续集成", "chi'xu'ji'cheng"},
    // Runtime
    {"垃圾回收", "la'ji'hui'shou"},
    {"内存泄漏", "nei'cun'xie'lou"},
    {"内存碎片", "nei'cun'sui'pian"},
    {"堆栈溢出", "dui'zhan'yi'chu"},
    {"线程局部存储", "xian'cheng'ju'bu'cun'chu"},
    {"原子操作", "yuan'zi'cao'zuo"},
    {"事件循环", "shi'jian'xun'huan"},
    {"互斥锁", "hu'chi'suo"},
    {"线程池", "xian'cheng'chi"},
    {"任务队列", "ren'wu'dui'lie"},
    {"资源竞争", "zi'yuan'jing'zheng"},
    {"异常堆栈", "yi'chang'dui'zhan"},
    {"调用链", "diao'yong'lian"},
    {"惰性加载", "duo'xing'jia'zai"},
    {"空指针", "kong'zhi'zhen"},
    // Data services
    {"数据库迁移", "shu'ju'ku'qian'yi"},
    {"读写分离", "du'xie'fen'li"},
    {"联合索引", "lian'he'suo'yin"},
    {"唯一约束", "wei'yi'yue'shu"},
    {"事务隔离", "shi'wu'ge'li"},
    {"行级锁", "hang'ji'suo"},
    {"连接池", "lian'jie'chi"},
    {"执行计划", "zhi'xing'ji'hua"},
    {"慢查询", "man'cha'xun"},
    {"分页查询", "fen'ye'cha'xun"},
    {"查询条件", "cha'xun'tiao'jian"},
    {"字段映射", "zi'duan'ying'she"},
    {"缓存失效", "huan'cun'shi'xiao"},
    {"消息队列", "xiao'xi'dui'lie"},
    {"序列化", "xu'lie'hua"},
    // Web development
    {"前端路由", "qian'duan'lu'you"},
    {"服务端渲染", "fu'wu'duan'xuan'ran"},
    {"客户端渲染", "ke'hu'duan'xuan'ran"},
    {"组件库", "zu'jian'ku"},
    {"状态管理", "zhuang'tai'guan'li"},
    {"虚拟列表", "xu'ni'lie'biao"},
    {"浏览器缓存", "liu'lan'qi'huan'cun"},
    {"浏览器扩展", "liu'lan'qi'kuo'zhan"},
    {"开发者工具", "kai'fa'zhe'gong'ju"},
    {"跨域请求", "kua'yu'qing'qiu"},
    {"预检请求", "yu'jian'qing'qiu"},
    {"内容安全策略", "nei'rong'an'quan'ce'lve"},
    {"跨站请求伪造", "kua'zhan'qing'qiu'wei'zao"},
    {"响应式布局", "xiang'ying'shi'bu'ju"},
    {"无障碍树", "wu'zhang'ai'shu"},
    // Version control
    {"远程仓库", "yuan'cheng'cang'ku"},
    {"本地分支", "ben'di'fen'zhi"},
    {"跟踪分支", "gen'zong'fen'zhi"},
    {"默认分支", "mo'ren'fen'zhi"},
    {"保护分支", "bao'hu'fen'zhi"},
    {"工作目录", "gong'zuo'mu'lu"},
    {"暂存区", "zan'cun'qu"},
    {"提交记录", "ti'jiao'ji'lu"},
    {"提交信息", "ti'jiao'xin'xi"},
    {"提交签名", "ti'jiao'qian'ming"},
    {"代码审查", "dai'ma'shen'cha"},
    {"合并请求", "he'bing'qing'qiu"},
    {"合并冲突", "he'bing'chong'tu"},
    {"问题追踪", "wen'ti'zhui'zong"},
    {"贡献指南", "gong'xian'zhi'nan"},
    // Testing
    {"单元测试", "dan'yuan'ce'shi"},
    {"集成测试", "ji'cheng'ce'shi"},
    {"端到端测试", "duan'dao'duan'ce'shi"},
    {"回归测试", "hui'gui'ce'shi"},
    {"冒烟测试", "mao'yan'ce'shi"},
    {"基准测试", "ji'zhun'ce'shi"},
    {"测试夹具", "ce'shi'jia'ju"},
    {"测试覆盖率", "ce'shi'fu'gai'lv"},
    {"最小复现", "zui'xiao'fu'xian"},
    {"复现步骤", "fu'xian'bu'zhou"},
    {"静态分析", "jing'tai'fen'xi"},
    {"代码格式化", "dai'ma'ge'shi'hua"},
    {"性能分析", "xing'neng'fen'xi"},
    {"火焰图", "huo'yan'tu"},
    {"断言失败", "duan'yan'shi'bai"},
    // Operations
    {"容器镜像", "rong'qi'jing'xiang"},
    {"基础镜像", "ji'chu'jing'xiang"},
    {"镜像仓库", "jing'xiang'cang'ku"},
    {"容器编排", "rong'qi'bian'pai"},
    {"反向代理", "fan'xiang'dai'li"},
    {"负载均衡", "fu'zai'jun'heng"},
    {"健康检查", "jian'kang'jian'cha"},
    {"滚动更新", "gun'dong'geng'xin"},
    {"灰度发布", "hui'du'fa'bu"},
    {"故障转移", "gu'zhang'zhuan'yi"},
    {"请求限流", "qing'qiu'xian'liu"},
    {"超时重试", "chao'shi'chong'shi"},
    {"日志轮转", "ri'zhi'lun'zhuan"},
    {"结构化日志", "jie'gou'hua'ri'zhi"},
    {"可观测性", "ke'guan'ce'xing"},
    // Travel
    {"通勤路线", "tong'qin'lu'xian"},
    {"打车定位", "da'che'ding'wei"},
    {"共享单车", "gong'xiang'dan'che"},
    {"末班地铁", "mo'ban'di'tie"},
    {"临时停车", "lin'shi'ting'che"},
    {"换乘通道", "huan'cheng'tong'dao"},
    {"临时改签", "lin'shi'gai'qian"},
    {"电子登机牌", "dian'zi'deng'ji'pai"},
    {"乘车二维码", "cheng'che'er'wei'ma"},
    {"地铁直达", "di'tie'zhi'da"},
    // Food
    {"冰美式", "bing'mei'shi"},
    {"冰拿铁", "bing'na'tie"},
    {"热拿铁", "re'na'tie"},
    {"堂食套餐", "tang'shi'tao'can"},
    {"外卖红包", "wai'mai'hong'bao"},
    {"无接触配送", "wu'jie'chu'pei'song"},
    {"免餐具", "mian'can'ju"},
    {"打包餐盒", "da'bao'can'he"},
    {"扫码点单", "sao'ma'dian'dan"},
    {"餐厅叫号", "can'ting'jiao'hao"},
    {"双人套餐", "shuang'ren'tao'can"},
    {"少油少盐", "shao'you'shao'yan"},
    {"外卖骑手", "wai'mai'qi'shou"},
    // Housing
    {"上门保洁", "shang'men'bao'jie"},
    {"入户光纤", "ru'hu'guang'xian"},
    {"物业管家", "wu'ye'guan'jia"},
    {"地下车库", "di'xia'che'ku"},
    {"装修押金", "zhuang'xiu'ya'jin"},
    {"门禁密码", "men'jin'mi'ma"},
    {"电费余额", "dian'fei'yu'e"},
    {"智能门锁", "zhi'neng'men'suo"},
    {"线上报修", "xian'shang'bao'xiu"},
    // Family
    {"家长群", "jia'zhang'qun"},
    {"课后托管", "ke'hou'tuo'guan"},
    {"儿童安全座椅", "er'tong'an'quan'zuo'yi"},
    {"儿童医保", "er'tong'yi'bao"},
    {"亲子活动", "qin'zi'huo'dong"},
    {"周末带娃", "zhou'mo'dai'wa"},
    {"家庭相册", "jia'ting'xiang'ce"},
    // Shopping and deliveries
    {"快递柜", "kuai'di'gui"},
    {"驿站取件", "yi'zhan'qu'jian"},
    {"上门取件", "shang'men'qu'jian"},
    {"到店自提", "dao'dian'zi'ti"},
    {"退货运费", "tui'huo'yun'fei"},
    {"原路退款", "yuan'lu'tui'kuan"},
    {"仅退款", "jin'tui'kuan"},
    {"店铺满减", "dian'pu'man'jian"},
    {"确认收货", "que'ren'shou'huo"},
    {"补寄配件", "bu'ji'pei'jian"},
    {"购物清单", "gou'wu'qing'dan"},
    // Messaging
    {"语音转文字", "yu'yin'zhuan'wen'zi"},
    {"群公告", "qun'gong'gao"},
    {"私聊一下", "si'liao'yi'xia"},
    {"语音留言", "yu'yin'liu'yan"},
    {"消息撤回", "xiao'xi'che'hui"},
    {"共享位置", "gong'xiang'wei'zhi"},
    {"通话记录", "tong'hua'ji'lu"},
    {"实时定位", "shi'shi'ding'wei"},
    {"转发链接", "zhuan'fa'lian'jie"},
    {"置顶聊天", "zhi'ding'liao'tian"},
    {"视频通话", "shi'pin'tong'hua"},
    // Time off
    {"临时请假", "lin'shi'qing'jia"},
    {"年假余额", "nian'jia'yu'e"},
    {"病假证明", "bing'jia'zheng'ming"},
    {"调休申请", "tiao'xiu'shen'qing"},
    {"请假半天", "qing'jia'ban'tian"},
    {"提前下班", "ti'qian'xia'ban"},
    {"陪产假", "pei'chan'jia"},
    {"育儿假", "yu'er'jia"},
    {"错峰休假", "cuo'feng'xiu'jia"},
    {"带薪年假", "dai'xin'nian'jia"},
    // Work
    {"线上会议", "xian'shang'hui'yi"},
    {"共享屏幕", "gong'xiang'ping'mu"},
    {"会议纪要", "hui'yi'ji'yao"},
    {"协作表格", "xie'zuo'biao'ge"},
    {"在线文档", "zai'xian'wen'dang"},
    {"提交报销", "ti'jiao'bao'xiao"},
    {"补打卡", "bu'da'ka"},
    {"会议室预约", "hui'yi'shi'yu'yue"},
    {"审批记录", "shen'pi'ji'lu"},
    {"办公用品", "ban'gong'yong'pin"},
    {"差旅报销", "chai'lv'bao'xiao"},
    // Study
    {"网课回放", "wang'ke'hui'fang"},
    {"学习打卡", "xue'xi'da'ka"},
    {"错题整理", "cuo'ti'zheng'li"},
    {"随堂测验", "sui'tang'ce'yan"},
    {"在线答疑", "zai'xian'da'yi"},
    {"自习室预约", "zi'xi'shi'yu'yue"},
    {"小组作业", "xiao'zu'zuo'ye"},
    {"模考成绩", "mo'kao'cheng'ji"},
    {"提交作业", "ti'jiao'zuo'ye"},
    // Local services
    {"社区团购", "she'qu'tuan'gou"},
    {"上门维修", "shang'men'wei'xiu"},
    {"线上挂号", "xian'shang'gua'hao"},
    {"异地就医", "yi'di'jiu'yi"},
    {"社保缴费", "she'bao'jiao'fei"},
    {"电子发票", "dian'zi'fa'piao"},
    {"自动续费", "zi'dong'xu'fei"},
    {"预约上门", "yu'yue'shang'men"},
    {"核销码", "he'xiao'ma"},
    {"住房公积金", "zhu'fang'gong'ji'jin"},
    {"服务网点", "fu'wu'wang'dian"},
    {"自助打印", "zi'zhu'da'yin"},
    {"电子医保卡", "dian'zi'yi'bao'ka"},
};

constexpr std::array<Term, 24> kHours{{
    {"零", "ling"}, {"一", "yi"}, {"两", "liang"}, {"三", "san"},
    {"四", "si"}, {"五", "wu"}, {"六", "liu"}, {"七", "qi"},
    {"八", "ba"}, {"九", "jiu"}, {"十", "shi"}, {"十一", "shi'yi"},
    {"十二", "shi'er"}, {"十三", "shi'san"}, {"十四", "shi'si"}, {"十五", "shi'wu"},
    {"十六", "shi'liu"}, {"十七", "shi'qi"}, {"十八", "shi'ba"}, {"十九", "shi'jiu"},
    {"二十", "er'shi"}, {"二十一", "er'shi'yi"}, {"二十二", "er'shi'er"}, {"二十三", "er'shi'san"},
}};

constexpr float kTermWeight = 1.0F;
constexpr float kCompoundWeight = 2.0F;

} // namespace

void PinyinEngine::loadSupplementalVocabulary() {
    auto &dict = *ime_->dict();
    const auto index = dict.dictSize();
    dict.addEmptyDict();
    const auto add = [&](std::string_view text, std::string_view reading, float weight) {
        // Reweighting existing words such as 安装包 crowds out unrelated phrases like 安装报警器.
        if (!isKnownWord(reading, text)) dict.addWord(index, reading, text, weight);
    };
    for (const auto &[text, reading] : kTerms) add(text, reading, kTermWeight);
    for (const auto &[text, reading] : kHours) {
        add(std::string(text) + "点半", std::string(reading) + "'dian'ban", kCompoundWeight);
    }

    // Duration suffixes need their own paths so 小时后 can compete with 时候.
    const auto duration = [&](const std::string &text, const std::string &reading) {
        add(text, reading, kCompoundWeight);
        add(text + "前", reading + "'qian", kTermWeight);
        add(text + "后", reading + "'hou", kTermWeight);
    };
    duration("半小时", "ban'xiao'shi");
    duration("半分钟", "ban'fen'zhong");
    duration("一刻钟", "yi'ke'zhong");
    for (const auto &[number, reading] : std::span(kHours).subspan(1, 12)) {
        const std::string text(number);
        const std::string pinyin(reading);
        duration(text + "分钟", pinyin + "'fen'zhong");
        duration(text + "小时", pinyin + "'xiao'shi");
        duration(text + "个小时", pinyin + "'ge'xiao'shi");
        duration(text + "个半小时", pinyin + "'ge'ban'xiao'shi");
    }
}

} // namespace modernime
