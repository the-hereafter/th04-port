# TH04 多语言

Option 第一页的语言行和 F12 的语言面板共用配置。支持日文、英文、简体中文和繁体中文。
网页可用 `?lang=ja-JP`、`?lang=en-US`、`?lang=zh-CN`、`?lang=zh-TW` 指定启动语言；无参数时读取存档设置。

原版标题、菜单贴图、右侧日文计分面板、HUD 数字及图标、Stage / Extra Stage、结局祝贺图文和署名保留原样。关卡奖励、得分登记和技术评价随语言切换。
日文游戏文本仍由原脚本和 CP932 字符串提供。网页通过 Canvas、Windows 通过 GDI 在运行时绘制字体，
半角 8×16、全角 16×16。无需外部位图字库。字形缓存只在运行时存在。

同一行按字符选用字体。四种语言的半角英文、数字和标点都沿用英文界面的 MS Gothic 字形。日文假名使用日文字形，共用汉字按文本语言选字形。F12 语言列表中的每个名称固定按自己的语言显示。

## 用词

- 简繁中文保留英文曲名和副标题，例如 `Alice Maestra`、`Bad Apple!!`、`少女绮想曲 ~ Capriccio`。关卡和音乐室共用同一条曲名。日文模式保留原作各处的写法。
- 关卡列表沿用 `Stage 1`、`Extra` 等标记。中文对话和曲评里用「一面」「四面道中」等说法。人物名在练习、对话和音乐室中保持一致，例如「艾丽／艾麗」。
- 难度名沿用 `Easy`、`Normal`、`Hard`、`Lunatic`、`Extra`。界面用 `Bomb`、`Power`、`Rank`、`BGM` 等常用词，结算保留原有英文项目名。说明、剧情和曲评按语境翻译，例如台词里作为实物的「炸弹」。
- 调整对白时保留原脚本的分框和字形计数，在语意停顿处分行，避免标点单独占行。

## 校对

`locales.json` 的简体中文列也用作查找键。修改这列时，同步更新源码中引用它的字符串。

修改 `portable` 中的 UTF-8 JSON，再从仓库根目录运行 `node scripts/generate-locales.mjs`，提交对应的 .inc 字符串表。
生成器检查框宽和行数，不生成任何字体资源。

- `locales.json`：练习、设置和录像等界面，顺序为简中、英文、日文、繁中。仅用于 Windows 的条目在末尾加上第五项 `"win32"`。
- `MenuText.json`：原 CP932 字节的十六进制键，值依次为英文、简中、繁中。
- `StoryText.json`：同样的三列译文。D 为对话，逐字显示按当前资源包里每个对话框的实际字形数推进。附带的日文字形数用于脚本无法识别时的回退。S 为关卡副标题，T 和 M 为曲名及曲评。脚本中的空头像指令占用编号，不另配译文。
- `EndingText.json`：E 后为角色、机体、结局类型及从 0 开始的页码。原脚本仍负责等待、淡入淡出和翻页。

## 文本来源

剧情、关卡名和音乐室译文根据下列页面及原脚本整理，按游戏框宽重新分行、精简措辞并校对角色名。繁中以 OpenCC 转换为基础。结局按原脚本分页翻译。以下署名和许可对应各自来源的文本，不涉及原游戏素材。

- THBWiki 贡献者（[CC BY-NC-SA 3.0](https://creativecommons.org/licenses/by-nc-sa/3.0/)）：
  [博丽灵梦](https://thwiki.cc/index.php?oldid=736194)、[雾雨魔理沙](https://thwiki.cc/index.php?oldid=679801)、
  [灵梦 Extra](https://thwiki.cc/index.php?oldid=626802)、[魔理沙 Extra](https://thwiki.cc/index.php?oldid=898827)、
  [东方幻想乡/Music](https://thwiki.cc/index.php?oldid=834297)。
- Touhou Wiki on Fandom contributors（[CC BY-SA](https://www.fandom.com/licensing)）：
  [Reimu](https://touhou.fandom.com/wiki/Special:PermanentLink/191169)、[Marisa](https://touhou.fandom.com/wiki/Special:PermanentLink/191170)、
  [Reimu Extra](https://touhou.fandom.com/wiki/Special:PermanentLink/190876)、[Marisa Extra](https://touhou.fandom.com/wiki/Special:PermanentLink/190877)、
  [Music](https://touhou.fandom.com/wiki/Special:PermanentLink/184703)。
  结局参考：[Reimu Good](https://touhou.fandom.com/wiki/Special:PermanentLink/191648)、
  [Reimu Bad](https://touhou.fandom.com/wiki/Special:PermanentLink/191634)、
  [Marisa Good](https://touhou.fandom.com/wiki/Special:PermanentLink/191649)、
  [Marisa Bad](https://touhou.fandom.com/wiki/Special:PermanentLink/191647)。
