#esp32静态注入mac地址用于消除网络中的ARP广播#

在一个机器人系统中，各个执行器（esp32）通过交换机连接，彼此进行通讯。

在实际的机器人运行中，发现执行器丢帧现象。

通过抓包发现，网络中有很多的arp包。

并不确定丢包现象是否由过多的arp包导致，现在设计一个实验，禁止不必要的arp包请求。

实验的硬件架构为：一个esp32充当AP，两个esp32充当Station，Station连接到AP的wifi，电脑也连接到AP的wifi，通过电脑上的抓包软件验证实验结果。

实验流程：在上电后，两个Station连接到AP的wifi，互相进行连接操作，规定时间之后，固定各个Station的ARP表，各自不再发ARP包。这期间，PC端的抓包软件一直抓网络中的包，观察实验结果。

由于5.2等高版本的IDF并不暴露LWIP中关于ARP的大部分配置，打开Component config → LWIP看不到很多配置选项，比如： 
     ARP table size
    (0) ETHARP_ALWAYS_INSERT
    (0) ETHARP_TRY_HARD
    [*] Enable ETHARP debug messages

所以采用在工程代码中添加~arp_station\components\lwip\port\esp32\include\lwipopts.h来进行配置

不过GARP的配置还是存在的，GARP在我们的实验中并不需要，需要关闭。

代码的逻辑是：两个Station都连接上了AP，并且获得了IP地址（Device1:192.168.4.4, Device2:192.168.4.3）。然后，代码中调用了inject_static_arp()函数，试图将对方的IP和MAC地址静态绑定到ARP表中。

实验的结果是：

36    0.920591    Intel_5f:91:00    Espressif_20:16:55    ARP    42    Who has 192.168.4.1? Tell 192.168.4.2

37    0.947532    Espressif_20:16:55    Intel_5f:91:00    ARP    42    192.168.4.1 is at f4:65:0b:20:16:55

169    5.926328    Intel_5f:91:00    Espressif_20:16:55    ARP    42    Who has 192.168.4.1? Tell 192.168.4.2

170    5.937989    Espressif_20:16:55    Intel_5f:91:00    ARP    42    192.168.4.1 is at f4:65:0b:20:16:55

293    11.178438    Espressif_11:84:28    Broadcast    ARP    42    ARP Announcement for 192.168.4.4

308    11.928231    Intel_5f:91:00    Espressif_20:16:55    ARP    42    Who has 192.168.4.1? Tell 192.168.4.2

309    11.939154    Espressif_20:16:55    Intel_5f:91:00    ARP    42    192.168.4.1 is at f4:65:0b:20:16:55

322    12.149525    Espressif_11:f7:d8    Broadcast    ARP    42    ARP Announcement for 192.168.4.3

415    16.201289    Espressif_11:f7:d8    Broadcast    ARP    42    Who has 192.168.4.4? Tell 192.168.4.3

之后全是：

444    17.423951    Intel_5f:91:00    Espressif_20:16:55    ARP    42    Who has 192.168.4.1? Tell 192.168.4.2

445    17.438927    Espressif_20:16:55    Intel_5f:91:00    ARP    42    192.168.4.1 is at f4:65:0b:20:16:55

之后一个多小时后有两条：

40457    6254.878419    Espressif_20:16:55    Broadcast    ARP    42    Who has 192.168.4.2? Tell 192.168.4.1

40458    6254.878455    Intel_5f:91:00    Espressif_20:16:55    ARP    42    192.168.4.2 is at e0:8f:4c:5f:91:00

总体能实现实验的目的，只是有一个问题一直不知道是原因：

415    16.201289    Espressif_11:f7:d8    Broadcast    ARP    42    Who has 192.168.4.4? Tell 192.168.4.3

按照原本的设计，固定时间之后Station之间的连接就固定了，但是在415帧这里，Station1还是广播了ARP包来问IP192.168.4.4的是谁。

这个问题一直不知道是什么原因导致的，修改之后也没能改正，不过也只有这一帧有这个包，之后的一个多小时中都没有类似的包发出，

实验目的：规定时间内建立连接，注入MAC地址，规定时间之后锁定ARP表，静止ARP包发送，算总体成功





