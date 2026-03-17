# nachos镜像构建说明：
# 将Dockerfile放入本地文件夹后，需要将OSCP.zip压缩包下“安装环境”目录下的文件
# 'gcc-2.8.1-mips.tar.gz'和'nachos-3.4-ualr-2022.tar.gz'复制到和Dockerfile同级的文件夹下。
# 使用 'docker build -t nachos:3.4 .' 命令构建镜像
# 使用 'docker run -it nachos:3.4' 运行镜像容器（注意，退出容器后会自动关闭，再次进入需要重新启动）
# 该容器构建后步骤到“测试Nachos threads”为止，后续操作前往课件PPT 'OSCP 32位Ubuntu安装Nachos -2022' 查看
FROM ubuntu:14.04

# 启用32位架构支持并安装必要的工具
RUN dpkg --add-architecture i386 && \
    apt-get update && apt-get install -y \
    build-essential \
    gcc \
    g++ \
    make \
    gcc-multilib \
    g++-multilib \
    libc6-dev-i386 \
    libc6-i386 \
    wget \
    curl \
    vim \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/*

ENV HOME=/home
ENV NACHOS_HOME=$HOME/oscp

WORKDIR $HOME

# 将交叉编译器复制到指定目录下
COPY ./gcc-2.8.1-mips.tar.gz mips.tar.gz

# 解压交叉编译器至/usr/local
RUN tar -zxvf mips.tar.gz -C /usr/local

# 将nachos复制到指定目录下
COPY ./nachos-3.4-ualr-2022.tar.gz nachos.tar.gz

# 解压nachos到指定目录
RUN mkdir $NACHOS_HOME && tar -zxvf nachos.tar.gz -C $NACHOS_HOME

RUN rm mips.tar.gz nachos.tar.gz

CMD ["/bin/bash"]