#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

/* TODO */
void SAVE()
{
    // trigger VM exit
    // 3000 is my custom code in rax
    syscall(3000); // probably this is what should be used to triggetr a VM exit in manager.c => syscall_handler.c  ; see https://www.man7.org/linux/man-pages/man2/syscall.2.html 
}

char *buff_1 = "Hello World !!!\n";
char *buff_2 = "Bye Bye !!!\n";

#define FILENAME "./ay_caramba.txt"

int main(void)
{
    int fd = open(FILENAME, O_RDWR | O_CREAT, 0777);
    write(fd, buff_1, strlen(buff_1));
    SAVE();
    write(fd, buff_2, strlen(buff_2));
    close(fd);
    return 0;
}
