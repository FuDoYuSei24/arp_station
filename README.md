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
