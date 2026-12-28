<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" sourcelanguage="en" language="zh-CN">
  <context>
    <name>About</name>
    <message>
      <location filename="../src/dialogs/about.cpp" line="+96"/>
      <source>About</source>
      <translation>关于</translation>
    </message>
    <message>
      <location line="+6"/>
      <source>Commit: %1</source>
      <translation>提交: %1</translation>
    </message>
    <message>
      <location line="+8"/>
      <source>Built on: %1</source>
      <translation>构建时间: %1</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Reborn author</source>
      <translation>Reborn 作者</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Original app author</source>
      <translation>原应用作者</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>License</source>
      <translation>许可证</translation>
    </message>
    <message>
      <location line="+6"/>
      <source>Visit Website</source>
      <translation>访问网站</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>Visit our official website.</source>
      <translation>访问我们的官方网站。</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Report a Bug</source>
      <translation>提交 Bug</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>Found a bug? Let us know so we can fix it!</source>
      <translation>发现 Bug？提交给我们修复！</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Help Translate</source>
      <translation>帮助翻译</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>Join our translation team on Crowdin.</source>
      <translation>加入我们的 Crowdin 翻译团队</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Version History</source>
      <translation>历史版本</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>List of changes made to the project.</source>
      <translation>项目的更新列表</translation>
    </message>
    <message>
      <location line="+4"/>
      <source>Authors</source>
      <translation>作者</translation>
    </message>
    <message>
      <source>Includes local changes</source>
      <translation>包含本地更改</translation>
    </message>
  </context>
  <context>
    <name>Apk</name>
    <message>
      <location filename="../src/apk/apk.h" line="+32"/>
      <source>%1 Error</source>
      <translation>%1 错误</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Error starting &lt;b&gt;%1&lt;/b&gt;</source>
      <translation>启动错误 &lt;b&gt;%1&lt;/b&gt;</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&quot;Apktool&quot; requires Java Runtime Environment.</source>
      <translation>&quot;Apktools&quot; 需要 Java Runtime 环境。</translation>
    </message>
    <message>
      <location line="+4"/>
      <location filename="../src/dialogs/about.cpp" line="-53"/>
      <location line="+1"/>
      <source>Download</source>
      <translation>下载</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>(check the PATH variable if JRE is already installed)</source>
      <translation>(若 JRE 已安装，请检查 PATH 变量)</translation>
    </message>
  </context>
  <context>
    <name>Apk::Packer</name>
    <message>
      <source>Unsupported attributes will be removed from AndroidManifest.xml: %1</source>
      <translation>将从 AndroidManifest.xml 中移除不支持的属性：%1</translation>
    </message>
    <message>
      <source>Check the signing files in Key Manager: %1</source>
      <translation>请在密钥管理器中检查签名文件：%1</translation>
    </message>
    <message>
      <source>Missing or unavailable tools: %1</source>
      <translation>工具缺失或不可用：%1</translation>
    </message>
    <message>
      <source>Save the APK outside the decoded project. This folder is temporary.</source>
      <translation>请将 APK 保存到解包后的项目文件夹之外。此文件夹为临时文件夹。</translation>
    </message>
    <message>
      <source>Cannot write the APK to: %1</source>
      <translation>无法将 APK 写入：%1</translation>
    </message>
    <message>
      <source>Cannot write to the temporary folder: %1</source>
      <translation>无法写入临时文件夹：%1</translation>
    </message>
    <message>
      <source>Check Properties: Minimum SDK (%1) must not exceed Target SDK (%2). Both must be positive.</source>
      <translation>请检查属性：最低 SDK (%1) 不能高于目标 SDK (%2)。两者都必须为正数。</translation>
    </message>
    <message>
      <source>Select apksigner in Repacking to sign an APK targeting API 30 or higher.</source>
      <translation>要为目标 API 为 30 或更高版本的 APK 签名，请在重新打包设置中选择 apksigner。</translation>
    </message>
    <message>
      <source>Only the open APK will be packed. Other splits are read-only and may be required for installation.</source>
      <translation>仅打包当前打开的 APK。其他拆分 APK 为只读，安装时可能需要这些文件。</translation>
    </message>
    <message>
      <source>Missing, changed or conflicting resource: %1</source>
      <translation>资源缺失、已更改或存在冲突：%1</translation>
    </message>
    <message>
      <source>PNG images will replace XML or vector artwork for: %1</source>
      <translation>以下资源的 XML 或矢量图形将替换为 PNG 图像：%1</translation>
    </message>
    <message>
      <source>Minimum SDK is %1. This APK contains adaptive icons that require API 26 or higher.</source>
      <translation>最低 SDK 版本为 %1。此 APK 中的自适应图标需要 API 26 或更高版本。</translation>
    </message>
    <message>
      <source>Could not save APK properties. Check for external changes.</source>
      <translation>无法保存 APK 属性。请检查文件是否在编辑器外被修改。</translation>
    </message>
    <message>
      <source>Some working files could not be restored.</source>
      <translation>无法还原部分工作文件。</translation>
    </message>
    <message>
      <location filename="../src/apk/apkpacker.cpp" line="+37"/>
      <source>Saving PNG icons...</source>
      <translation>正在保存 PNG 图标...</translation>
    </message>
    <message>
      <location line="+11"/>
      <source>Saving string resources...</source>
      <translation>正在保存字符串资源...</translation>
    </message>
    <message>
      <location line="+9"/>
      <source>Packing APK...</source>
      <translation>正在打包 APK...</translation>
    </message>
    <message>
      <location line="+136"/>
      <source>Signing APK...</source>
      <translation>正在签名 APK...</translation>
    </message>
    <message>
      <location line="+224"/>
      <source>Optimizing APK...</source>
      <translation>正在优化 APK...</translation>
    </message>
    <message>
      <location line="+54"/>
      <source>Could not create output APK file.</source>
      <translation>不能创建 APK 文件。</translation>
    </message>
    <message>
      <location line="+6"/>
      <location line="+4"/>
      <source>APK successfully packed!</source>
      <translation>APK 打包成功！</translation>
    </message>
    <message>
      <source>%1 failed. APK was not saved.</source>
      <translation>%1 失败。未保存 APK。</translation>
    </message>
    <message>
      <source>Another packing operation is still running.</source>
      <translation>另一项打包操作仍在进行中。</translation>
    </message>
    <message>
      <source>Could not save icon changes.</source>
      <translation>无法保存对图标的更改。</translation>
    </message>
    <message>
      <source>Could not remove old signature files.</source>
      <translation>无法移除旧签名文件。</translation>
    </message>
    <message>
      <source>Could not save string resources.</source>
      <translation>无法保存字符串资源。</translation>
    </message>
    <message>
      <source>Saving APK...</source>
      <translation>正在保存 APK...</translation>
    </message>
    <message>
      <source>Checking APK alignment...</source>
      <translation>正在检查 APK 对齐情况...</translation>
    </message>
    <message>
      <source>Verifying APK signature...</source>
      <translation>正在验证 APK 签名...</translation>
    </message>
    <message>
      <source>%1 failed. APK was not saved. Select apksigner in Repacking and try again.</source>
      <translation>%1 失败。未保存 APK。请在“重新打包”中选择 apksigner 后重试。</translation>
    </message>
    <message>
      <source>%1 did not produce a valid APK.</source>
      <translation>%1 未生成有效的 APK。</translation>
    </message>
  </context>
  <context>
    <name>Apk::Unpacker</name>
    <message>
      <location filename="../src/apk/apkunpacker.cpp" line="+261"/>
      <location filename="../src/dialogs/mainwindow.cpp" line="+1133"/>
      <source>Unpacking APK...</source>
      <translation>正在解压 APK...</translation>
    </message>
    <message>
      <location line="+15"/>
      <source>Reading AndroidManifest.xml...</source>
      <translation>正在读取 AndroidManifest.xml...</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Checking split APK resources...</source>
      <translation>正在检查拆分 APK 资源...</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Building icon list...</source>
      <translation>正在构建图标列表...</translation>
    </message>
    <message>
      <location line="+5"/>
      <source>APK successfully loaded</source>
      <translation>APK 加载成功</translation>
    </message>
  </context>
  <context>
    <name>Authors</name>
    <message>
      <location filename="../src/dialogs/authors.cpp" line="+16"/>
      <location line="+27"/>
      <source>Authors</source>
      <translation>作者</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Translators</source>
      <translation>翻译者</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Contributors</source>
      <translation>贡献者</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Support APK Icon Editor Reborn</source>
      <translation>支持 APK Icon Editor Reborn</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Original APK Icon Editor Donators</source>
      <translation>原 APK Icon Editor 捐赠者</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Special Thanks</source>
      <translation>特别感谢</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Testers</source>
      <translation>测试者</translation>
    </message>
  </context>
  <context>
    <name>Cloud</name>
    <message>
      <location filename="../src/core/cloud.cpp" line="+77"/>
      <source>Check the code you entered.</source>
      <translation>请检查您输入的代码。</translation>
    </message>
    <message>
      <location line="+30"/>
      <location line="+38"/>
      <source>Error uploading APK to %1.</source>
      <translation>APK 上传至 %1 出错。</translation>
    </message>
    <message>
      <location line="-32"/>
      <source>Code: %1</source>
      <translation>代码: %1</translation>
    </message>
    <message>
      <location line="+2"/>
      <location line="+31"/>
      <location line="+49"/>
      <source>Upload Error</source>
      <translation>上传错误</translation>
    </message>
    <message>
      <location line="-65"/>
      <source>Uploaded: %1</source>
      <translation>已上传: %1</translation>
    </message>
    <message>
      <location line="+4"/>
      <source>MiB</source>
      <translation>MiB（兆二进制字节）</translation>
    </message>
    <message>
      <location line="+3"/>
      <source>Finishing upload. Please wait...</source>
      <translation>正在结束上传。请稍后...</translation>
    </message>
    <message>
      <location line="+9"/>
      <source>Timeout expired. Check your Internet connection.</source>
      <translation>超时时间已到。请检查网络连接。</translation>
    </message>
    <message>
      <location line="+40"/>
      <source>Reading local file...</source>
      <translation>正在读取本地文件...</translation>
    </message>
    <message>
      <location line="+9"/>
      <source>Could not open local file.</source>
      <translation>无法打开本地文件。</translation>
    </message>
    <message>
      <location line="+12"/>
      <source>Checking if you are logged in...</source>
      <translation>正在检查您是否登陆...</translation>
    </message>
  </context>
  <context>
    <name>EffectsDialog</name>
    <message>
      <location filename="../src/dialogs/effectsdialog.cpp" line="+99"/>
      <source>Effects</source>
      <translation>特效</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Rotation</source>
      <translation>旋转</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Flip Horizontal</source>
      <translation>水平翻转</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Flip Vertical</source>
      <translation>垂直翻转</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Color Overlay</source>
      <translation>颜色覆盖</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Intensity:</source>
      <translation>强度:</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Rounded</source>
      <translation>圆角</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Blur</source>
      <translation>模糊</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Select Color</source>
      <translation>选择颜色</translation>
    </message>
  </context>
  <context>
    <name>FileBox</name>
    <message>
      <location filename="../src/widgets/filebox.cpp" line="+61"/>
      <source>All Files</source>
      <translation>所有文件</translation>
    </message>
  </context>
  <context>
    <name>Icon</name>
    <message>
      <source>Removed</source>
      <translation>已移除</translation>
    </message>
    <message>
      <source>Mode: monochrome only</source>
      <translation>模式：仅单色图层</translation>
    </message>
    <message>
      <source>Foreground</source>
      <translation>前景</translation>
    </message>
    <message>
      <source>Background</source>
      <translation>背景</translation>
    </message>
    <message>
      <source>Monochrome</source>
      <translation>单色图层</translation>
    </message>
    <message>
      <source>Combined icon</source>
      <translation>合成图标</translation>
    </message>
    <message>
      <source>Hour and minute hands</source>
      <translation>时针和分针</translation>
    </message>
    <message>
      <source>Date and weekday</source>
      <translation>日期和星期</translation>
    </message>
    <message>
      <source>Edits affect only the static icon.</source>
      <translation>编辑仅影响静态图标。</translation>
    </message>
    <message>
      <source>No compatible live layers found.</source>
      <translation>未找到兼容的动态图层。</translation>
    </message>
    <message>
      <source>The launcher or system theme may change this icon.</source>
      <translation>启动器或系统主题可能会更改此图标。</translation>
    </message>
    <message>
      <source>Day %1</source>
      <translation>%1 日</translation>
    </message>
    <message>
      <source>%1 (disabled)</source>
      <translation>%1（已停用）</translation>
    </message>
    <message>
      <source>%1 (disabled, round)</source>
      <translation>%1（已停用，圆形）</translation>
    </message>
    <message>
      <location filename="../src/apk/icon.cpp" line="+244"/>
      <source>Application icon</source>
      <translation>应用图标</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Application roundIcon</source>
      <translation>应用圆形图标</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Launcher activity icon</source>
      <translation>启动器 Activity 图标</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Launcher activity roundIcon</source>
      <translation>启动器 Activity 圆形图标</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Launcher activity-alias icon</source>
      <translation>启动器 Activity 别名图标</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Launcher activity-alias roundIcon</source>
      <translation>启动器 Activity 别名圆形图标</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Launcher icon</source>
      <translation>启动器图标</translation>
    </message>
    <message>
      <location line="+24"/>
      <source>TV Banner</source>
      <translation>电视横幅</translation>
    </message>
    <message>
      <location line="+8"/>
      <source>Bitmap icon</source>
      <translation>位图图标</translation>
    </message>
    <message>
      <location line="+0"/>
      <location line="+6"/>
      <source>Launcher entry:</source>
      <translation>启动器入口:</translation>
    </message>
    <message>
      <location line="-2"/>
      <source>Adaptive XML icon</source>
      <translation>自适应 XML 图标</translation>
    </message>
    <message>
      <location line="+4"/>
      <source>XML:</source>
      <translation>XML 文件:</translation>
    </message>
    <message>
      <location line="+3"/>
      <source>Preview source:</source>
      <translation>预览来源:</translation>
    </message>
    <message>
      <location line="+7"/>
      <source>Split APK resources:</source>
      <translation>拆分 APK 资源:</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Used for preview only; split APK repacking is not supported yet.</source>
      <translation>仅用于预览；暂不支持重新打包拆分 APK。</translation>
    </message>
    <message>
      <location line="+9"/>
      <source>Loaded read-only; this icon resolves from base APK resources.</source>
      <translation>已以只读方式加载；此图标从基础 APK 资源解析。</translation>
    </message>
    <message>
      <location line="+4"/>
      <source>Foreground:</source>
      <translation>前景:</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>inline XML/vector layer</source>
      <translation>内联 XML/矢量层</translation>
    </message>
    <message>
      <location line="+4"/>
      <source>Vector/XML foreground</source>
      <translation>矢量/XML 前景</translation>
    </message>
    <message>
      <location line="+3"/>
      <source>Background:</source>
      <translation>背景:</translation>
    </message>
    <message>
      <location line="+6"/>
      <location line="+12"/>
      <source>Not resolved</source>
      <translation>未解析</translation>
    </message>
    <message>
      <location line="-8"/>
      <source>Monochrome:</source>
      <translation>单色:</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>inline layer</source>
      <translation>内联层</translation>
    </message>
    <message>
      <location line="+6"/>
      <source>Vector/XML monochrome layer</source>
      <translation>矢量/XML 单色层</translation>
    </message>
    <message>
      <location line="+4"/>
      <source>Used by Android themed icons; not used for the normal preview.</source>
      <translation>由 Android 主题图标使用；普通预览不使用。</translation>
    </message>
    <message>
      <location line="+3"/>
      <source>Write-back:</source>
      <translation>写回:</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Mode: foreground-only replacement</source>
      <translation>模式: 仅替换前景</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Target: custom bitmap foreground</source>
      <translation>目标: 自定义位图前景</translation>
    </message>
    <message>
      <source>XML drawable launcher icon</source>
      <translation>使用 XML 可绘制资源的启动图标</translation>
    </message>
    <message>
      <source>Resource:</source>
      <translation>资源：</translation>
    </message>
    <message>
      <source>Root tag:</source>
      <translation>根标签：</translation>
    </message>
    <message>
      <source>Rendered XML drawable</source>
      <translation>渲染后的 XML 可绘制资源</translation>
    </message>
    <message>
      <source>Mode: preview/export only</source>
      <translation>模式：仅预览和导出</translation>
    </message>
    <message>
      <source>Read-only split APK resource</source>
      <translation>拆分 APK 中的只读资源</translation>
    </message>
    <message>
      <source>Legacy bitmap alternative</source>
      <translation>旧版位图</translation>
    </message>
    <message>
      <source>Mode: replace foreground and background</source>
      <translation>模式：替换前景和背景</translation>
    </message>
    <message>
      <source>composed XML layers with AOSP-style layer inset</source>
      <translation>按 AOSP 规则应用图层内边距后合成的 XML 图层</translation>
    </message>
  </context>
  <context>
    <name>InputDialog</name>
    <message>
      <location filename="../src/dialogs/dialogs.cpp" line="+81"/>
      <source>Paste</source>
      <translation>粘贴</translation>
    </message>
  </context>
  <context>
    <name>KeyCreator</name>
    <message>
      <location filename="../src/dialogs/keymanager.cpp" line="+231"/>
      <source>Password (KeyStore)</source>
      <translation>密码 (KeyStore)</translation>
    </message>
    <message>
      <location line="+1"/>
      <location line="+3"/>
      <source>Confirm Password</source>
      <translation>确认密码</translation>
    </message>
    <message>
      <location line="-2"/>
      <source>Alias</source>
      <translation>别名</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Password (Alias)</source>
      <translation>密码 (别名)</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Validity (Years)</source>
      <translation>有效期 (年)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>First and Last Name</source>
      <translation>姓名</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Organizational Unit</source>
      <translation>组织单位</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Organization</source>
      <translation>组织</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>City or Locality</source>
      <translation>城市或地区</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>State or Province</source>
      <translation>州或省</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Country Code</source>
      <translation>国家代码</translation>
    </message>
    <message>
      <location line="+24"/>
      <location line="+28"/>
      <source>Password must be at least 6 characters.</source>
      <translation>密码必须至少6个字符。</translation>
    </message>
    <message>
      <location line="-21"/>
      <location line="+14"/>
      <source>Passwords do not match.</source>
      <translation>密码不匹配。</translation>
    </message>
    <message>
      <location line="-7"/>
      <source>Enter alias name.</source>
      <translation>请输入别名。</translation>
    </message>
    <message>
      <location line="+52"/>
      <source>%1: invalid parameters</source>
      <translation>%1: 无效参数</translation>
    </message>
    <message>
      <location line="+5"/>
      <source>Error starting %1.
Check your JDK installation and PATH environment variable.</source>
      <translation>启动 %1 出错。
请检查您的 JDK 安装情况和 PATH 环境变量。</translation>
    </message>
    <message>
      <location line="+7"/>
      <source>KeyStore successfully created/updated!</source>
      <translation>KeyStore 创建/更新成功！</translation>
    </message>
  </context>
  <context>
    <name>KeyManager</name>
    <message>
      <location line="-249"/>
      <source>Key Manager</source>
      <translation>密钥管理器</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Requires JDK</source>
      <translation>需要 JDK</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>KeyStore</source>
      <translation>密钥库</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Create &amp;New KeyStore or Alias</source>
      <translation>创建新的 KeyStore 或别名(&amp;N)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Alias</source>
      <translation>别名</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Alias Password</source>
      <translation>别名密码</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>KeyStore Password</source>
      <translation>KeyStore 密码</translation>
    </message>
  </context>
  <context>
    <name>MainWindow</name>
    <message>
      <source>Preflight check</source>
      <translation>打包前检查</translation>
    </message>
    <message>
      <source>Fix before packing</source>
      <translation>请在打包前修复以下问题</translation>
    </message>
    <message>
      <source>Warnings</source>
      <translation>警告</translation>
    </message>
    <message>
      <source>Close</source>
      <translation>关闭</translation>
    </message>
    <message>
      <source>Set Minimum SDK to %1</source>
      <translation>将最低 SDK 版本设为 %1</translation>
    </message>
    <message>
      <source>Discard layer edits?</source>
      <translation>放弃对图层的更改吗？</translation>
    </message>
    <message>
      <source>Could not edit all densities. Check for empty or solid masks and read-only resources.</source>
      <translation>无法编辑所有密度的图标。请检查是否有空白或纯色蒙版，或只读资源。</translation>
    </message>
    <message>
      <source>Replacement image</source>
      <translation>替换图像</translation>
    </message>
    <message>
      <source>Inline XML: %1</source>
      <translation>内嵌 XML：%1</translation>
    </message>
    <message>
      <source>Save layer XML</source>
      <translation>保存图层 XML</translation>
    </message>
    <message>
      <source>Save layer PNG</source>
      <translation>将图层保存为 PNG</translation>
    </message>
    <message>
      <source>Replace the existing file?
%1</source>
      <translation>替换现有文件？
%1</translation>
    </message>
    <message>
      <source>Could not save the layer to:
%1</source>
      <translation>无法将图层保存到：
%1</translation>
    </message>
    <message>
      <source>Default</source>
      <translation>默认</translation>
    </message>
    <message>
      <source>Layout direction</source>
      <translation>布局方向</translation>
    </message>
    <message>
      <source>Left to right</source>
      <translation>从左到右</translation>
    </message>
    <message>
      <source>Right to left</source>
      <translation>从右到左</translation>
    </message>
    <message>
      <source>Auto</source>
      <translation>自动</translation>
    </message>
    <message>
      <source>Resource diagnostics...</source>
      <translation>资源诊断...</translation>
    </message>
    <message>
      <source>Cancel</source>
      <translation>取消</translation>
    </message>
    <message>
      <source>All resources</source>
      <translation>所有资源</translation>
    </message>
    <message>
      <source>Day</source>
      <translation>日间</translation>
    </message>
    <message>
      <source>Night</source>
      <translation>夜间</translation>
    </message>
    <message>
      <source>Return to editing</source>
      <translation>返回编辑</translation>
    </message>
    <message>
      <source>Resource preview (read-only)</source>
      <translation>资源预览（只读）</translation>
    </message>
    <message>
      <source>No icons match this configuration.</source>
      <translation>没有与此配置匹配的图标。</translation>
    </message>
    <message>
      <source>Current date</source>
      <translation>当前日期</translation>
    </message>
    <message>
      <source>Current time</source>
      <translation>当前时间</translation>
    </message>
    <message>
      <source>Show disabled launcher icons</source>
      <translation>显示已停用的启动图标</translation>
    </message>
    <message>
      <location filename="../src/apk/manifestmodel.cpp" line="+54"/>
      <source>Version Code</source>
      <translation>版本代码</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Version Name</source>
      <translation>版本名称</translation>
    </message>
    <message>
      <location line="+3"/>
      <location filename="../src/apk/titlesmodel.cpp" line="+116"/>
      <source>Application Name</source>
      <translation>应用名称</translation>
    </message>
    <message>
      <location filename="../src/apk/titlesmodel.cpp" line="+1"/>
      <source>Language</source>
      <translation>语言</translation>
    </message>
    <message>
      <location filename="../src/core/globals.cpp" line="+48"/>
      <source>Supported Formats</source>
      <translation>支持的格式</translation>
    </message>
    <message>
      <location line="+2"/>
      <location filename="../src/dialogs/mainwindow.cpp" line="-19"/>
      <source>All Files</source>
      <translation>所有文件</translation>
    </message>
    <message>
      <location filename="../src/dialogs/mainwindow.cpp" line="-502"/>
      <source>Reset?</source>
      <translation>是否重置？</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>Reset settings to default?</source>
      <translation>重置默认设置？</translation>
    </message>
    <message>
      <location line="+44"/>
      <source>CLICK HERE
(or drag APK and icons)</source>
      <translation>点击这里
(或者拖拽 APK 和图标到这里)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Icons</source>
      <translation>图标</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Translations</source>
      <translation>翻译</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Properties</source>
      <translation>属性</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Icon size preset:</source>
      <translation>图标大小预设：</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Building icon list...</source>
      <translation>正在构建图标列表...</translation>
    </message>
    <message>
      <source>Adaptive Icon Preview Shape</source>
      <translation>自适应图标预览形状</translation>
    </message>
    <message>
      <source>Adaptive Icon Preview Mode</source>
      <translation>自适应图标预览模式</translation>
    </message>
    <message>
      <source>Normal</source>
      <translation>普通</translation>
    </message>
    <message>
      <source>Themed Monochrome</source>
      <translation>主题单色</translation>
    </message>
    <message>
      <source>No Mask</source>
      <translation>无蒙版</translation>
    </message>
    <message>
      <source>Circle</source>
      <translation>圆形</translation>
    </message>
    <message>
      <source>Rounded Square</source>
      <translation>圆角方形</translation>
    </message>
    <message>
      <source>Squircle</source>
      <translation>超椭圆</translation>
    </message>
    <message>
      <location line="+1"/>
      <location line="+26"/>
      <source>Apply to All</source>
      <translation>应用所有</translation>
    </message>
    <message>
      <location line="-25"/>
      <location line="+1"/>
      <location line="+1"/>
      <source>Upload to %1</source>
      <translation>上传至 %1</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Enable Upload to Cloud Storages</source>
      <translation>启用上传到云存储</translation>
    </message>
    <message>
      <location line="+1"/>
      <location line="+484"/>
      <source>Pack APK</source>
      <translation>打包 APK</translation>
    </message>
    <message>
      <location line="-483"/>
      <source>&amp;File</source>
      <translation>文件(&amp;F)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Icon</source>
      <translation>图标(&amp;I)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;View</source>
      <translation>查看(&amp;V)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Settings</source>
      <translation>设置(&amp;S)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Help</source>
      <translation>帮助(&amp;H)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Open APK</source>
      <translation>打开 APK(&amp;O)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Export (Pack) APK</source>
      <translation>导出 (打包) APK(&amp;E)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Recent APKs</source>
      <translation>最近打开的的 APK(&amp;R)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Explore APK &amp;Contents</source>
      <translation>浏览 APK 内容(&amp;C)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Close APK</source>
      <translation>关闭 APK(&amp;C)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>E&amp;xit</source>
      <translation>退出(&amp;X)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Clear List</source>
      <translation>清空列表(&amp;C)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>No Recent Files</source>
      <translation>没有最近打开的文件</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Replace &amp;Icon</source>
      <translation>替换图标(&amp;I)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Save Icon</source>
      <translation>保存图标(&amp;S)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Remove Icon</source>
      <translation>移除图标</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Scale to &amp;Fit</source>
      <translation>缩放以适合(&amp;F)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Resize Icon</source>
      <translation>调整图标尺寸(&amp;R)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Revert &amp;Original</source>
      <translation>还原初始(&amp;O)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>E&amp;ffects</source>
      <translation>特效(&amp;F)</translation>
    </message>
    <message>
      <location line="+2"/>
      <location line="+1"/>
      <source>&amp;Add Icon</source>
      <translation>添加图标(&amp;A)</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Preview Background &amp;Color</source>
      <translation>预览背景颜色(&amp;C)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Repacking</source>
      <translation>重新打包(&amp;R)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Key Manager</source>
      <translation>密钥管理器</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Language</source>
      <translation>语言(&amp;L)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Help Translate</source>
      <translation>帮助翻译</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>&amp;Theme</source>
      <translation>主题(&amp;T)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>System</source>
      <translation>系统</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Light</source>
      <translation>浅色</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Dark</source>
      <translation>深色</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Auto-check for Updates</source>
      <translation>自动检查更新</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Associate .APK</source>
      <translation>关联 .APK</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Reset Settings</source>
      <translation>重置设置</translation>
    </message>
    <message>
      <location line="+1"/>
      <location line="+550"/>
      <location line="+18"/>
      <source>FAQ</source>
      <translation>常见问题</translation>
    </message>
    <message>
      <location line="-567"/>
      <source>Visit Website</source>
      <translation>访问网站</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Report a Bug</source>
      <translation>提交 Bug</translation>
    </message>
    <message>
      <location line="+1"/>
      <location line="+7"/>
      <source>Donate</source>
      <translation>捐款</translation>
    </message>
    <message>
      <location line="-6"/>
      <source>Logs</source>
      <translation>日志</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Open Log File</source>
      <translation>打开日志文件</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Open Log Directory</source>
      <translation>打开日志目录</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Check for &amp;Updates</source>
      <translation>检查更新(&amp;U)</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>About Qt</source>
      <translation>关于 Qt</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>About %1</source>
      <translation>关于 %1</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Processing</source>
      <translation>正在处理</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Uploading</source>
      <translation>正在上传</translation>
    </message>
    <message>
      <location line="+45"/>
      <source>Apply the current icon to all sizes?</source>
      <translation>应用当前图标到所有尺寸？</translation>
    </message>
    <message>
      <location line="+11"/>
      <source>Apply the current application name to all translations?</source>
      <translation>应用当前的应用程序名称到所有翻译？</translation>
    </message>
    <message>
      <location line="+149"/>
      <source>Split APK Resources</source>
      <translation>拆分 APK 资源</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>This adaptive icon uses resources from split APK files. Split APK resources are supported for preview only; replacing and repacking split APK sets is not supported yet.</source>
      <translation>此自适应图标使用拆分 APK 文件中的资源。拆分 APK 资源目前仅支持预览；暂不支持替换并重新打包拆分 APK 集。</translation>
    </message>
    <message>
      <location line="+9"/>
      <source>Import Icon</source>
      <translation>导入图标</translation>
    </message>
    <message>
      <location line="+8"/>
      <location line="+49"/>
      <source>Can&apos;t Load Icon</source>
      <translation>无法加载图标</translation>
    </message>
    <message>
      <location line="-49"/>
      <location line="+49"/>
      <source>You are trying to load invalid or unsupported icon.</source>
      <translation>您正在试图加载无效或不支持的图标。</translation>
    </message>
    <message>
      <location line="-20"/>
      <source>Resize?</source>
      <translation>是否调整尺寸？</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Icon you are trying to load is off-size.
Resize automatically?</source>
      <translation>您试图加载的图标尺寸不符。
是否自动调整尺寸？</translation>
    </message>
    <message>
      <location line="+35"/>
      <source>Save Icon</source>
      <translation>保存图标</translation>
    </message>
    <message>
      <location line="+30"/>
      <source>Resize Icon</source>
      <translation>调整图标尺寸</translation>
    </message>
    <message>
      <location line="+85"/>
      <source>Open APK</source>
      <translation>打开 APK</translation>
    </message>
    <message>
      <location line="+9"/>
      <source>File not found</source>
      <translation>没有找到文件</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>Could not find APK:
%1</source>
      <translation>无法找到 APK:
%1</translation>
    </message>
    <message>
      <location line="+43"/>
      <source>Enter the KeyStore password:</source>
      <translation>请输入 KeyStore 密码：</translation>
    </message>
    <message>
      <location line="+3"/>
      <source>Enter the alias:</source>
      <translation>请输入别名：</translation>
    </message>
    <message>
      <location line="+3"/>
      <source>Enter the alias password:</source>
      <translation>请输入别名密码：</translation>
    </message>
    <message>
      <location line="+77"/>
      <source>Could not find FAQ file:
%1</source>
      <translation>找不到 FAQ 文件:
%1</translation>
    </message>
    <message>
      <location line="+18"/>
      <source>Could not open FAQ file:
%1</source>
      <translation>无法打开 FAQ 文件:
%1</translation>
    </message>
    <message>
      <location line="+34"/>
      <location line="+26"/>
      <location line="+5"/>
      <location line="+2"/>
      <source>Update</source>
      <translation>更新</translation>
    </message>
    <message>
      <location line="-32"/>
      <source>%1 v%2 is available.
Download?</source>
      <translation>有新版本 %1 v%2 可用。
是否下载？</translation>
    </message>
    <message>
      <location line="+25"/>
      <source>Could not check for updates.</source>
      <translation>无法检查更新。</translation>
    </message>
    <message>
      <location line="+5"/>
      <source>No release version was found.</source>
      <translation>未找到发布版本。</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>%1 is up to date.</source>
      <translation>%1 已是最新版本。</translation>
    </message>
    <message>
      <location line="+0"/>
      <source>Latest version: %1</source>
      <translation>最新版本: %1</translation>
    </message>
    <message>
      <location line="+8"/>
      <source>Allow access to %1 in your browser and paste the provided code here:</source>
      <translation>允许浏览器访问 %1 并将提供的代码粘贴到这里：</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Authorization</source>
      <translation>授权</translation>
    </message>
    <message>
      <location line="+51"/>
      <source>Are you sure you want to delete this icon?</source>
      <translation>确定要删除此图标吗？</translation>
    </message>
    <message>
      <location line="+9"/>
      <source>Discard Changes?</source>
      <translation>丢弃更改？</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>APK has been modified. Discard changes?</source>
      <translation>APK 已被修改。是否丢弃修改？</translation>
    </message>
    <message>
      <source>Import Mask...</source>
      <translation>导入蒙版...</translation>
    </message>
    <message>
      <source>Paste Android Path...</source>
      <translation>粘贴 Android 路径...</translation>
    </message>
    <message>
      <source>Remove Selected Mask...</source>
      <translation>移除所选蒙版...</translation>
    </message>
    <message>
      <source>Mask name</source>
      <translation>蒙版名称</translation>
    </message>
    <message>
      <source>Could not load the saved mask.</source>
      <translation>无法加载已保存的蒙版。</translation>
    </message>
    <message>
      <source>Invalid or empty mask. Check the Android path.</source>
      <translation>蒙版无效或为空。请检查 Android 路径。</translation>
    </message>
    <message>
      <source>Use a PNG with transparency, a static SVG or an Android mask. The mask must have both visible and transparent areas.</source>
      <translation>请选择带透明度的 PNG、静态 SVG 或 Android 蒙版。蒙版必须同时包含可见区域和透明区域。</translation>
    </message>
    <message>
      <source>Could not save the mask.</source>
      <translation>无法保存蒙版。</translation>
    </message>
    <message>
      <source>Remove</source>
      <translation>移除</translation>
    </message>
    <message>
      <source>Remove the saved mask? The original file will not be deleted.</source>
      <translation>移除已保存的蒙版？原始文件将保留。</translation>
    </message>
    <message>
      <source>Could not remove the mask.</source>
      <translation>无法移除蒙版。</translation>
    </message>
    <message>
      <source>Export All Icons...</source>
      <translation>导出所有图标...</translation>
    </message>
    <message>
      <source>Export Preview...</source>
      <translation>导出预览...</translation>
    </message>
    <message>
      <source>Monochrome Palette</source>
      <translation>单色调色板</translation>
    </message>
    <message>
      <source>Automatic</source>
      <translation>自动</translation>
    </message>
    <message>
      <source>Custom</source>
      <translation>自定义</translation>
    </message>
    <message>
      <source>Foreground Color...</source>
      <translation>前景颜色...</translation>
    </message>
    <message>
      <source>Background Color...</source>
      <translation>背景颜色...</translation>
    </message>
    <message>
      <source>Teardrop</source>
      <translation>水滴形</translation>
    </message>
    <message>
      <source>Hexagon</source>
      <translation>六边形</translation>
    </message>
    <message>
      <source>Octagon</source>
      <translation>八边形</translation>
    </message>
    <message>
      <source>XML Drawable Icon</source>
      <translation>XML 可绘制资源图标</translation>
    </message>
    <message>
      <source>This XML icon uses split APK resources. You can preview and export it, but not replace it.</source>
      <translation>此 XML 图标使用拆分 APK 中的资源。您可以预览和导出该图标，但不能替换它。</translation>
    </message>
    <message>
      <source>Could not replace all adaptive icon layers. Check for read-only split resources.</source>
      <translation>无法替换自适应图标的所有图层。请检查拆分 APK 中是否有只读资源。</translation>
    </message>
    <message>
      <source>Export Preview</source>
      <translation>导出预览</translation>
    </message>
    <message>
      <source>Replace the existing PNG?
%1</source>
      <translation>是否替换现有的 PNG 文件？
%1</translation>
    </message>
    <message>
      <source>Could not export the preview to:
%1</source>
      <translation>无法将预览导出到以下文件：
%1</translation>
    </message>
    <message>
      <source>Replace the existing APK?
%1</source>
      <translation>是否替换现有的 APK？
%1</translation>
    </message>
    <message>
      <source>Android Activities</source>
      <translation>Android 活动</translation>
    </message>
  </context>
  <context>
    <name>ManifestModel</name>
    <message>
      <location filename="../src/apk/manifestmodel.cpp" line="-2"/>
      <source>Minimum SDK</source>
      <translation>最低 SDK</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Target SDK</source>
      <translation>目标 SDK</translation>
    </message>
  </context>
  <context>
    <name>ResizeDialog</name>
    <message>
      <location filename="../src/dialogs/dialogs.cpp" line="+132"/>
      <source>Width:</source>
      <translation>宽度:</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Height:</source>
      <translation>高度:</translation>
    </message>
  </context>
  <context>
    <name>TitlesModel</name>
    <message>
      <location filename="../src/apk/titlesmodel.cpp" line="+1"/>
      <source>Resource</source>
      <translation>资源</translation>
    </message>
  </context>
  <context>
    <name>ToolDialog</name>
    <message>
      <location filename="../src/dialogs/tooldialog.cpp" line="+79"/>
      <source>Repacking</source>
      <translation>重新打包</translation>
    </message>
    <message>
      <location line="+2"/>
      <source>Decompile %1</source>
      <translation>解压缩 %1</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Sign APK</source>
      <translation>签名 APK</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Optimize APK</source>
      <translation>优化 APK</translation>
    </message>
    <message>
      <location line="+1"/>
      <source>Temporary Directory</source>
      <translation>临时目录</translation>
    </message>
  </context>
  <context>
    <name>UpdateWorker</name>
    <message>
      <location filename="../src/core/updater.cpp" line="+95"/>
      <source>Could not find release version in the update response.</source>
      <translation>无法在更新响应中找到发布版本。</translation>
    </message>
    <message>
      <location line="+4"/>
      <source>Update server returned HTTP %1.</source>
      <translation>更新服务器返回 HTTP %1。</translation>
    </message>
  </context>
  <context>
    <name>AdaptiveReplacementDialog</name>
    <message>
      <source>Leave unchanged</source>
      <translation>保持不变</translation>
    </message>
    <message>
      <source>Use foreground alpha</source>
      <translation>使用前景的 Alpha 通道</translation>
    </message>
    <message>
      <source>Custom image</source>
      <translation>自定义图像</translation>
    </message>
    <message>
      <source>Remove layer</source>
      <translation>移除图层</translation>
    </message>
    <message>
      <source>The mask is empty. Choose an image with visible artwork.</source>
      <translation>蒙版为空。请选择含有可见图案的图像。</translation>
    </message>
    <message>
      <source>The mask is solid. Choose an image with a transparent background.</source>
      <translation>蒙版为纯色。请选择背景透明的图像。</translation>
    </message>
    <message>
      <source>No layer</source>
      <translation>无图层</translation>
    </message>
    <message>
      <source>Choose monochrome image</source>
      <translation>选择单色图像</translation>
    </message>
    <message>
      <source>Could not load the monochrome image.</source>
      <translation>无法加载单色图像。</translation>
    </message>
    <message>
      <source>XML Icon Replacement</source>
      <translation>替换 XML 图标</translation>
    </message>
    <message>
      <source>Adaptive Icon Replacement</source>
      <translation>自适应图标替换</translation>
    </message>
    <message>
      <source>Current icon</source>
      <translation>当前图标</translation>
    </message>
    <message>
      <source>New icon</source>
      <translation>新图标</translation>
    </message>
    <message>
      <source>New foreground</source>
      <translation>新前景</translation>
    </message>
    <message>
      <source>Densities:</source>
      <translation>屏幕密度：</translation>
    </message>
    <message>
      <source>%1 variants</source>
      <translation>%1 个变体</translation>
    </message>
    <message>
      <source>This launcher entry will use a PNG for each density instead of the XML drawable. The original XML and other entries will stay unchanged.</source>
      <translation>此启动器条目将为每种屏幕密度使用一个 PNG 文件来替代 XML 可绘制资源。原始 XML 和其他条目保持不变。</translation>
    </message>
    <message>
      <source>Replace</source>
      <translation>替换</translation>
    </message>
    <message>
      <source>Foreground only</source>
      <translation>仅替换前景</translation>
    </message>
    <message>
      <source>Entire icon</source>
      <translation>整个图标</translation>
    </message>
    <message>
      <source>Keep current</source>
      <translation>保留当前背景</translation>
    </message>
    <message>
      <source>Keep original</source>
      <translation>保留原始背景</translation>
    </message>
    <message>
      <source>Choose background color</source>
      <translation>选择背景颜色</translation>
    </message>
    <message>
      <source>Image...</source>
      <translation>图片...</translation>
    </message>
    <message>
      <source>Remove background image</source>
      <translation>移除背景图片</translation>
    </message>
    <message>
      <source>Background:</source>
      <translation>背景:</translation>
    </message>
    <message>
      <source>Choose background image</source>
      <translation>选择背景图片</translation>
    </message>
    <message>
      <source>Could not load the background image.</source>
      <translation>无法加载背景图片。</translation>
    </message>
    <message>
      <source>Also update legacy bitmap alternatives</source>
      <translation>同时更新旧版位图</translation>
    </message>
    <message>
      <source>No legacy alternatives</source>
      <translation>没有旧版位图</translation>
    </message>
    <message>
      <source>Legacy alternatives include read-only split resources</source>
      <translation>旧版位图包含来自拆分 APK 的只读资源</translation>
    </message>
    <message>
      <source>Legacy: %1 files will be updated</source>
      <translation>旧版位图：将更新 %1 个文件</translation>
    </message>
    <message>
      <source>Legacy: %1 files unchanged</source>
      <translation>旧版位图：%1 个文件保持不变</translation>
    </message>
  </context>
  <context>
    <name>IconsProxy</name>
    <message>
      <source>Dynamic</source>
      <translation>动态</translation>
    </message>
    <message>
      <source>Adaptive XML</source>
      <translation>自适应 XML</translation>
    </message>
    <message>
      <source>Bitmap - Legacy</source>
      <translation>位图 - 旧版</translation>
    </message>
    <message>
      <source>Adaptive preview unavailable</source>
      <translation>无法预览自适应图标</translation>
    </message>
  </context>
  <context>
    <name>ResourceDialog</name>
    <message>
      <source>Other language or region</source>
      <translation>其他语言或地区</translation>
    </message>
    <message>
      <source>Closer language match preferred</source>
      <translation>优先使用更匹配的语言版本</translation>
    </message>
    <message>
      <source>Other layout direction</source>
      <translation>其他布局方向</translation>
    </message>
    <message>
      <source>Direction-specific file preferred</source>
      <translation>优先使用与所选方向匹配的文件</translation>
    </message>
    <message>
      <source>Selected</source>
      <translation>已选择</translation>
    </message>
    <message>
      <source>Alternative</source>
      <translation>备选项</translation>
    </message>
    <message>
      <source>Separate variant</source>
      <translation>独立变体</translation>
    </message>
    <message>
      <source>Other format</source>
      <translation>其他格式</translation>
    </message>
    <message>
      <source>Other day/night mode</source>
      <translation>日夜模式不符</translation>
    </message>
    <message>
      <source>Requires newer API</source>
      <translation>需要更高的 API 级别</translation>
    </message>
    <message>
      <source>Requires API 26</source>
      <translation>需要 API 26</translation>
    </message>
    <message>
      <source>Mode-specific file preferred</source>
      <translation>优先使用当前模式的文件</translation>
    </message>
    <message>
      <source>Inherited</source>
      <translation>继承</translation>
    </message>
    <message>
      <source>Resolved</source>
      <translation>已解析</translation>
    </message>
    <message>
      <source>Unresolved</source>
      <translation>未解析</translation>
    </message>
    <message>
      <source>Cycle or depth limit</source>
      <translation>循环引用或达到深度上限</translation>
    </message>
    <message>
      <source>No matching icon</source>
      <translation>没有匹配的图标</translation>
    </message>
    <message>
      <source>Resource diagnostics</source>
      <translation>资源诊断</translation>
    </message>
    <message>
      <source>Showing original sources, before edits.</source>
      <translation>此处显示编辑前的原始资源。</translation>
    </message>
    <message>
      <source>Resolution</source>
      <translation>结果</translation>
    </message>
    <message>
      <source>Score</source>
      <translation>分数</translation>
    </message>
    <message>
      <source>Source or value</source>
      <translation>来源或值</translation>
    </message>
    <message>
      <source>Report truncated.</source>
      <translation>报告已截断。</translation>
    </message>
    <message>
      <source>Unrendered icons in this APK</source>
      <translation>此 APK 中未能显示的图标</translation>
    </message>
    <message>
      <source>Lowest score wins within a resource. Ties are broken by file path.</source>
      <translation>每个资源优先选择分数最低的选项。分数相同时按文件路径排序。</translation>
    </message>
    <message>
      <source>Density preference: anydpi, exact match, nearest higher, nodpi, nearest lower. Unqualified files count as mdpi.</source>
      <translation>密度优先顺序：anydpi、完全匹配、最接近的更高密度、nodpi、最接近的更低密度。未指定密度时按 mdpi 处理。</translation>
    </message>
    <message>
      <source>No resource details available.</source>
      <translation>没有可用的资源详情。</translation>
    </message>
    <message>
      <source>Close</source>
      <translation>关闭</translation>
    </message>
    <message>
      <source>Copy report</source>
      <translation>复制报告</translation>
    </message>
  </context>
  <context>
    <name>IconExportDialog</name>
    <message>
      <source>Layers</source>
      <translation>图层</translation>
    </message>
    <message>
      <source>Include layer XML</source>
      <translation>包含图层 XML</translation>
    </message>
    <message>
      <source>Files: %1</source>
      <translation>文件数：%1</translation>
    </message>
    <message>
      <source>Export stopped. Files saved: %1</source>
      <translation>导出已停止。已保存文件数：%1</translation>
    </message>
    <message>
      <source>Files saved: %1</source>
      <translation>已保存文件数：%1</translation>
    </message>
    <message>
      <source>Export All Icons</source>
      <translation>导出所有图标</translation>
    </message>
    <message>
      <source>Original images</source>
      <translation>原始图像</translation>
    </message>
    <message>
      <source>Previews</source>
      <translation>预览图</translation>
    </message>
    <message>
      <source>Branches</source>
      <translation>分支</translation>
    </message>
    <message>
      <source>Variants</source>
      <translation>变体</translation>
    </message>
    <message>
      <source>Densities</source>
      <translation>像素密度</translation>
    </message>
    <message>
      <source>Dynamic</source>
      <translation>动态</translation>
    </message>
    <message>
      <source>Adaptive</source>
      <translation>自适应</translation>
    </message>
    <message>
      <source>Legacy</source>
      <translation>旧版</translation>
    </message>
    <message>
      <source>Standard</source>
      <translation>标准</translation>
    </message>
    <message>
      <source>Monochrome</source>
      <translation>单色</translation>
    </message>
    <message>
      <source>Folder:</source>
      <translation>文件夹：</translation>
    </message>
    <message>
      <source>Choose folder</source>
      <translation>选择文件夹</translation>
    </message>
    <message>
      <source>Export</source>
      <translation>导出</translation>
    </message>
    <message>
      <source>Cancel</source>
      <translation>取消</translation>
    </message>
    <message>
      <source>Open folder</source>
      <translation>打开文件夹</translation>
    </message>
    <message>
      <source>Retry</source>
      <translation>重试</translation>
    </message>
    <message>
      <source>ZIP archive</source>
      <translation>ZIP 压缩包</translation>
    </message>
    <message>
      <source>File:</source>
      <translation>文件：</translation>
    </message>
    <message>
      <source>Save ZIP archive</source>
      <translation>保存 ZIP 压缩包</translation>
    </message>
    <message>
      <source>ZIP export requires the jar tool from the JDK.</source>
      <translation>导出为 ZIP 需要使用 JDK 中的 jar 工具。</translation>
    </message>
    <message>
      <source>Creating ZIP archive...</source>
      <translation>正在创建 ZIP 压缩包...</translation>
    </message>
    <message>
      <source>Could not create ZIP archive.</source>
      <translation>无法创建 ZIP 压缩包。</translation>
    </message>
    <message>
      <source>Export stopped. No ZIP archive was saved.</source>
      <translation>已停止导出，未保存 ZIP 压缩包。</translation>
    </message>
    <message>
      <source>PNG files in ZIP: %1</source>
      <translation>压缩包中的 PNG 文件数：%1</translation>
    </message>
    <message>
      <source>PNG files: %1</source>
      <translation>PNG 文件数：%1</translation>
    </message>
    <message>
      <source>Export failed after %1 files: %2</source>
      <translation>已导出 %1 个文件，随后导出失败：%2</translation>
    </message>
    <message>
      <source>Export stopped. PNG files saved: %1</source>
      <translation>已停止导出。已保存 %1 个 PNG 文件</translation>
    </message>
    <message>
      <source>PNG files saved: %1</source>
      <translation>已保存 %1 个 PNG 文件</translation>
    </message>
    <message>
      <source>Close</source>
      <translation>关闭</translation>
    </message>
  </context>
<context>
    <name>LayerButton</name>
    <message>
      <source>Edit layer</source>
      <translation>编辑图层</translation>
    </message>
    <message>
      <source>Edit monochrome layer...</source>
      <translation>编辑单色图层...</translation>
    </message>
    <message>
      <source>Add monochrome layer...</source>
      <translation>添加单色图层...</translation>
    </message>
</context>
  <context>
    <name>LayerCanvas</name>
    <message>
      <source>Original</source>
      <translation>原图</translation>
    </message>
    <message>
      <source>Result</source>
      <translation>效果图</translation>
    </message>
  </context>
  <context>
    <name>LayerEditor</name>
    <message>
      <source>Zoom in</source>
      <translation>放大</translation>
    </message>
    <message>
      <source>Zoom out</source>
      <translation>缩小</translation>
    </message>
    <message>
      <source>Preview zoom</source>
      <translation>预览缩放比例</translation>
    </message>
    <message>
      <source>Fit preview to window</source>
      <translation>使预览适应窗口大小</translation>
    </message>
    <message>
      <source>No layer</source>
      <translation>无图层</translation>
    </message>
    <message>
      <source>Image</source>
      <translation>图像</translation>
    </message>
    <message>
      <source>Inline XML</source>
      <translation>内嵌 XML</translation>
    </message>
    <message>
      <source>Layer editor</source>
      <translation>图层编辑器</translation>
    </message>
    <message>
      <source>Densities: %1</source>
      <translation>密度数量：%1</translation>
    </message>
    <message>
      <source>Undo</source>
      <translation>撤销</translation>
    </message>
    <message>
      <source>Redo</source>
      <translation>重做</translation>
    </message>
    <message>
      <source>Apply</source>
      <translation>应用</translation>
    </message>
    <message>
      <source>Cancel</source>
      <translation>取消</translation>
    </message>
    <message>
      <source>Layer</source>
      <translation>图层</translation>
    </message>
    <message>
      <source>Themed</source>
      <translation>主题图标</translation>
    </message>
    <message>
      <source>Compare with original</source>
      <translation>与原图对比</translation>
    </message>
    <message>
      <source>Safe zone</source>
      <translation>安全区域</translation>
    </message>
    <message>
      <source>Snap to guides</source>
      <translation>吸附到参考线</translation>
    </message>
    <message>
      <source>Snap to grid</source>
      <translation>吸附到网格</translation>
    </message>
    <message>
      <source>Snap to the horizontal and vertical centre lines. Hold Alt to move freely.</source>
      <translation>吸附到水平和垂直中心线。按住 Alt 键可自由移动。</translation>
    </message>
    <message>
      <source>Snap to a 6 dp grid. Hold Alt to move freely.</source>
      <translation>吸附到间距为 6 dp 的网格。按住 Alt 键可自由移动。</translation>
    </message>
    <message>
      <source>Preview density</source>
      <translation>预览密度</translation>
    </message>
    <message>
      <source>Icon layers</source>
      <translation>图标图层</translation>
    </message>
    <message>
      <source>Restore layer</source>
      <translation>还原图层</translation>
    </message>
    <message>
      <source>Original</source>
      <translation>原图</translation>
    </message>
    <message>
      <source>Result</source>
      <translation>效果图</translation>
    </message>
    <message>
      <source>Replace image...</source>
      <translation>替换图像...</translation>
    </message>
    <message>
      <source>Background color</source>
      <translation>背景颜色</translation>
    </message>
    <message>
      <source>Image...</source>
      <translation>图像...</translation>
    </message>
    <message>
      <source>Remove background image</source>
      <translation>移除背景图像</translation>
    </message>
    <message>
      <source>Enter a color as #RRGGBB.</source>
      <translation>请按 #RRGGBB 格式输入颜色。</translation>
    </message>
    <message>
      <source>From foreground</source>
      <translation>从前景生成</translation>
    </message>
    <message>
      <source>Remove monochrome layer</source>
      <translation>移除单色图层</translation>
    </message>
    <message>
      <source>Foreground alpha</source>
      <translation>前景 Alpha 通道</translation>
    </message>
    <message>
      <source>Size and position</source>
      <translation>大小和位置</translation>
    </message>
    <message>
      <source>Reset size and position</source>
      <translation>重置大小和位置</translation>
    </message>
    <message>
      <source>Scale</source>
      <translation>缩放比例</translation>
    </message>
    <message>
      <source>Horizontal offset</source>
      <translation>水平偏移</translation>
    </message>
    <message>
      <source>Vertical offset</source>
      <translation>垂直偏移</translation>
    </message>
    <message>
      <source>Offset</source>
      <translation>偏移</translation>
    </message>
    <message>
      <source>Fit</source>
      <translation>适应</translation>
    </message>
    <message>
      <source>Fill</source>
      <translation>填充</translation>
    </message>
    <message>
      <source>Center</source>
      <translation>居中</translation>
    </message>
    <message>
      <source>The monochrome layer must have visible and transparent areas.</source>
      <translation>单色图层必须同时包含可见区域和透明区域。</translation>
    </message>
    <message>
      <source>Modified</source>
      <translation>已修改</translation>
    </message>
  </context>
  <context>
    <name>ReviewDialog</name>
    <message>
      <source>Restore</source>
      <translation>还原</translation>
    </message>
    <message>
      <source>Revert all changes in %1?</source>
      <translation>要撤销“%1”中的所有更改吗？</translation>
    </message>
    <message>
      <source>Restore group: %1</source>
      <translation>还原分组：%1</translation>
    </message>
    <message>
      <source>Restore original value: %1</source>
      <translation>还原原始值：%1</translation>
    </message>
    <message>
      <source>Bring back changes</source>
      <translation>恢复更改</translation>
    </message>
    <message>
      <source>Restore all</source>
      <translation>全部还原</translation>
    </message>
    <message>
      <source>Restore icon</source>
      <translation>还原图标</translation>
    </message>
    <message>
      <source>Revert all changes?</source>
      <translation>要撤销所有更改吗？</translation>
    </message>
    <message>
      <source>Restore all layers of this icon?</source>
      <translation>要还原此图标的所有图层吗？</translation>
    </message>
    <message>
      <source>Changes to revert: %1</source>
      <translation>要撤销的更改数：%1</translation>
    </message>
    <message>
      <source>Parameter</source>
      <translation>参数</translation>
    </message>
    <message>
      <source>Change</source>
      <translation>更改</translation>
    </message>
    <message>
      <source>Size</source>
      <translation>尺寸</translation>
    </message>
    <message>
      <source>Review Changes</source>
      <translation>查看更改</translation>
    </message>
    <message>
      <source>Changes</source>
      <translation>更改</translation>
    </message>
    <message>
      <source>Side by side</source>
      <translation>并排比较</translation>
    </message>
    <message>
      <source>Split comparison</source>
      <translation>滑动分隔线比较</translation>
    </message>
    <message>
      <source>Before</source>
      <translation>更改前</translation>
    </message>
    <message>
      <source>After</source>
      <translation>更改后</translation>
    </message>
    <message>
      <source>Not present</source>
      <translation>不存在</translation>
    </message>
    <message>
      <source>Added</source>
      <translation>已添加</translation>
    </message>
    <message>
      <source>New mask</source>
      <translation>新蒙版</translation>
    </message>
    <message>
      <source>No changes</source>
      <translation>没有更改</translation>
    </message>
    <message>
      <source>Whole icon</source>
      <translation>完整图标</translation>
    </message>
    <message>
      <source>File</source>
      <translation>文件</translation>
    </message>
    <message>
      <source>Themed icon</source>
      <translation>主题图标</translation>
    </message>
    <message>
      <source>Changed</source>
      <translation>已更改</translation>
    </message>
    <message>
      <source>Layers: %1</source>
      <translation>图层数：%1</translation>
    </message>
    <message>
      <source>Unchanged</source>
      <translation>未更改</translation>
    </message>
  </context>
</TS>
