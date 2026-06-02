PCT-100 按键中断检测与非阻塞消抖实验说明
========================================

一、实验名称
------------
ESP32-C3 软件开发：PCT-100 项目按键外部中断检测子模块实现，并将按键消抖 delay 改为非阻塞延时。

二、实验目的
------------
1. 掌握 ESP32-C3 GPIO 输入、上拉输入、下降沿外部中断的配置方法。
2. 理解机械按键抖动产生的原因，以及阻塞式 delay 消抖对主循环任务的影响。
3. 掌握“中断服务函数只置位标志、主循环处理业务”的嵌入式编程原则。
4. 使用 millis() 实现非阻塞按键消抖，保证继电器等周期任务不被按键处理阻塞。
5. 将按键中断检测子模块集成到 PCT-100 工程，并完成编译验证。

三、实验硬件与软件要求
----------------------
1. 硬件平台：PCT-100 实训板，主控为 ESP32-C3。
2. 按键输入：KEY1 = GPIO20，KEY2 = GPIO21，使用 INPUT_PULLDOWN，下拉输入，按下为高电平。
3. 传感器输入：DS18B20 接 GPIO10，光敏传感器 ADC 接 GPIO1。
4. 继电器输出：灯泡接 GPIO6，风扇接 GPIO7，输出 HIGH 吸合，LOW 断开。
5. 开发环境：Arduino ESP32 core 3.3.8，开发板选择 ESP32C3 Dev Module。
6. 串口参数：115200 bps。

四、功能要求
------------
1. 外部中断检测：
   - KEY1、KEY2 均配置为上升沿 RISING 触发。
   - 按键按下时进入对应中断服务函数。
   - 中断服务函数内只能设置标志位，不允许 delay()、Serial.print()、while 等耗时或阻塞操作。

2. 非阻塞消抖：
   - 禁止在按键消抖中使用 delay()。
   - 禁止使用 while 等待按键松手。
   - 使用 millis() 记录消抖开始时间。
   - 默认消抖时间 KEY_DEBOUNCE_MS = 20 ms。
   - 消抖时间到达后再读取 GPIO 电平，高电平确认为有效按下。

3. 事件输出：
   - KEY1 为自锁总开关，KEY1 打开后才允许本地控制。
   - 系统上电默认进入自动模式。
   - 手动模式下，KEY2 短按后，灯泡/风扇按 00、01、10、11、00 轮流切换。
   - KEY2 长按 1500 ms 后，在手动模式和自动模式之间切换。
   - 自动模式下，KEY2 短按无效；温度控制风扇，光敏 ADC 控制灯泡。
   - 光敏 ADC <= 1700 时灯泡关闭，ADC >= 1900 时灯泡打开。
   - KEY1 关闭后，灯泡和风扇立即断开。

4. 系统并行性：
   - 按键消抖使用 millis() 状态机完成。
   - 主循环 loop() 中不得存在按键相关阻塞代码。

五、模块划分
------------
1. key.h / key.cpp：按键输入、非阻塞消抖状态机、按键事件输出。
2. exti.h / exti.cpp：外部中断初始化、中断服务函数、中断标志位。
3. led.h / led.cpp：WS2812 初始化控制。
4. relay.h / relay.cpp：灯泡、风扇继电器 GPIO 初始化与输出控制。
5. sensor.h / sensor.cpp：DS18B20 温度与光敏 ADC 采集。
6. PCT-100.ino：系统初始化、主循环任务调度、模式与控制逻辑。

六、实现规程计划
----------------
步骤 1：确认工程基础模块
检查 PCT-100.ino、key.cpp、exti.cpp、led.cpp、relay.cpp，确认已有 LED、继电器、按键和中断模块。

步骤 2：抽离阻塞式按键逻辑
删除按键处理中的 delay(10)，删除 key_scan() 中等待按键松手的 while 语句。

步骤 3：建立按键状态机
在 key.cpp 中增加以下状态变量：
- key_stable_state：记录当前稳定状态，取值 KEY_PRESSED 或 KEY_RELEASED。
- key_press_event：记录一次有效按下事件。
- key_debounce_active：记录当前是否处于消抖检测中。
- key_debounce_start：记录消抖开始时刻。

步骤 4：实现消抖启动函数
key_start_debounce() 使用 millis() 记录当前时间，并进入消抖检测状态。该函数不等待、不阻塞。

步骤 5：实现按键任务函数
key_task() 每次被调用时只做少量判断：
- 如果按键处于已按下状态并检测到高电平，则启动松手消抖。
- 如果当前未处于消抖状态，立即返回。
- 如果 millis() - key_debounce_start 小于 KEY_DEBOUNCE_MS，立即返回。
- 消抖时间到达后读取按键电平，若稳定状态发生变化则更新状态。
- 当稳定状态由松开变为按下时，产生一次 key_press_event。

步骤 6：保留兼容接口 key_scan()
key_scan() 内部调用 key_task()。如果检测到 key_press_event，则清除事件并返回 KEY_PRESSED；否则返回 KEY_RELEASED。

步骤 7：改造外部中断子模块
exti_init() 中调用 key_init() 初始化按键 GPIO，并使用 attachInterrupt(digitalPinToInterrupt(KEY_PIN), key_isr, RISING) 绑定上升沿中断。
key_isr() 使用 IRAM_ATTR 修饰，并且只执行 key_int_flag = 1。

步骤 8：集成到主循环
PCT-100.ino 的 loop() 中：
- 发现 key_int_flag == 1 时，调用 key_start_debounce()，然后清除 key_int_flag。
- 每轮循环调用 key_task() 和 sensor_task()，分别处理按键状态机和传感器采集。
- 默认自动模式下由 DS18B20 控制风扇、光敏 ADC 控制灯泡。
- 手动模式下 KEY2 短按控制灯泡/风扇四状态循环。

步骤 9：编译验证
使用 Arduino CLI 对 ESP32-C3 目标板进行编译，确认无语法和链接错误。

七、核心程序流程
----------------
1. 上电后 setup() 初始化串口、LED、继电器和按键外部中断。
2. 按键未按下时，KEY_PIN 因内部下拉保持低电平。
3. 按键按下时，KEY_PIN 从低电平变为高电平，触发上升沿中断。
4. key_isr() 只设置 key_int_flag = 1，然后立即退出。
5. loop() 检测到 key_int_flag 后启动 20 ms 非阻塞消抖。
6. 消抖时间未到时，loop() 继续执行继电器等其他任务。
7. 消抖时间到达后，key_task() 再次读取 KEY_PIN。
8. 若 KEY_PIN 仍为高电平，判定为有效按下，生成一次按键事件。
9. loop() 消费按键事件，KEY2 短按在手动模式下切换继电器状态，KEY2 长按切换自动/手动模式。
10. 松手后 key_task() 更新稳定状态，为下一次按下做准备。

八、详细操作教程
----------------
1. 打开工程目录：
   D:\桌面\file\PCT-100

2. 确认 Arduino 开发板配置：
   - Board：ESP32C3 Dev Module
   - USB CDC On Boot：Enabled
   - CPU Frequency：160MHz
   - Flash Size：4MB
   - Upload Speed：921600 或 115200

3. 确认代码文件：
   - PCT-100.ino：主程序。
   - key.h / key.cpp：按键非阻塞消抖。
   - exti.h / exti.cpp：外部中断。
   - led.h / led.cpp：LED。
   - relay.h / relay.cpp：继电器。

4. 编译命令参考：
   arduino-cli compile -b esp32:esp32:esp32c3:CDCOnBoot=cdc D:\桌面\file\PCT-100

5. 下载命令参考：
   arduino-cli upload -b esp32:esp32:esp32c3:CDCOnBoot=cdc -p COM口号 D:\桌面\file\PCT-100

6. 串口监视器：
   - 波特率选择 115200。
   - 复位后应看到“PCT-100 自动模式启动，光敏ADC低灭灯，光敏ADC高开灯”。
   - 上电默认自动模式，KEY1 打开后自动读取温度和光敏 ADC。
   - 长按 KEY2 超过 1500 ms，应看到“进入手动模式”或“进入自动模式”。
   - 手动模式下短按 KEY2，应看到灯泡/风扇状态按 00、01、10、11 轮流切换。
   - 自动模式下，每隔约 1 秒会打印温度、光敏 ADC、灯泡和风扇状态。

九、验收标准
------------
1. 编译通过，无报错。
2. 复位后串口能输出启动信息。
3. KEY1 关闭时，灯泡和风扇必须保持断开。
4. 上电默认进入自动模式。
5. 手动模式下，每短按一次 KEY2，灯泡/风扇状态按 00、01、10、11、00 循环。
6. KEY2 长按 1500 ms 后切换手动/自动模式，松开后不应额外触发短按切换。
7. 自动模式下，温度 >= 30C 开风扇，温度 <= 28C 关风扇。
8. 自动模式下，光敏 ADC <= 1700 关灯泡，ADC >= 1900 开灯泡。
9. KEY1 从打开切换为关闭后，灯泡和风扇立即断开。
10. 代码中按键消抖部分不包含 delay() 和 while 等阻塞等待。

十、本次编译结果
----------------
编译命令：
arduino-cli compile -b esp32:esp32:esp32c3:CDCOnBoot=cdc --clean D:\桌面\file\PCT-100

编译结果：
Sketch uses 310668 bytes (23%) of program storage space.
Global variables use 14860 bytes (4%) of dynamic memory, leaving 312820 bytes for local variables.

十一、常见问题
--------------
1. 按键没有反应：
   - 检查 KEY_PIN 是否与硬件原理图一致。
   - 检查按键是否为按下接地、松开上拉的低电平有效结构。
   - 检查 exti_init() 是否被 setup() 调用。

2. LED 多次翻转：
   - 适当增大 KEY_DEBOUNCE_MS，例如改为 30 ms。
   - 检查按键线缆是否过长或接触不良。

3. 串口没有输出：
   - 确认 USB CDC On Boot 已启用。
   - 确认串口监视器波特率为 115200。
   - 确认选择了正确 COM 口。

4. 下载失败：
   - 按住 BOOT 键后点击下载，开始下载后松开。
   - 降低 Upload Speed 到 115200。
   - 检查 USB 数据线是否支持数据传输。
