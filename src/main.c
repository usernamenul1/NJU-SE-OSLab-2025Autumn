#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <nanomsg/nn.h>
#include <nanomsg/bus.h>
#include "protocol.h"
#include "node.h"
#include "cmd.h"
#include "tx.h"
#include "block.h"

#define MSG_QUEUE_SIZE 100

extern Message msg_queue[MSG_QUEUE_SIZE];
extern int msg_queue_head;
extern int msg_queue_tail;
extern pthread_mutex_t msg_queue_mutex;
extern pthread_cond_t msg_queue_cond;

void *send_thread_func() {
    Message msg;
    
    while (1) {
        pthread_mutex_lock(&msg_queue_mutex);
        while (msg_queue_head == msg_queue_tail) {
            pthread_cond_wait(&msg_queue_cond, &msg_queue_mutex);
        }
        msg = msg_queue[msg_queue_head];
        msg_queue_head = (msg_queue_head + 1) % MSG_QUEUE_SIZE;
        pthread_mutex_unlock(&msg_queue_mutex);
        
        send_message(&msg);
    }
    return NULL;
}

void *receive_thread_func() {
    Message msg;
    
    while (1) {
        if (receive_message(&msg) < 0) {
            continue;
        }
        
        switch (msg.type) {
            case NODE_BROADCAST: {
                Node node;
                deserialize_node(msg.content, &node);
                // 如果成功添加了新节点，则广播给其他节点
                if (add_node(&node) == 1) {
                    send_node(&node);
                }
                break;
            }
            case TX_BROADCAST: {
                Tx tx;
                deserialize_tx(msg.content, &tx);
                add_tx(&tx);
                break;
            }
            case BLOCK_BROADCAST: {
                Block block;
                deserialize_block(msg.content, &block);
                add_block(&block);
                break;
            }
            default:
                break;
        }
    }
    return NULL;
}

void *cmd_thread_func() {
    char cmd[CMD_SIZE];
    while (1) {
        if (fgets(cmd, sizeof(cmd), stdin) == NULL) {
            break;
        }
        printf("$ %s", cmd);
        process_cmd(cmd);
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <node>\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    snprintf(node_local, sizeof(node_local), "%s", argv[argc-1]);
    srand(node_local[4]);

    // config init
    if (init_config() < 0) {
        exit(EXIT_FAILURE);
    }

    // socket init
    if (init_socket() < 0) {
        exit(EXIT_FAILURE);
    }

    pthread_t send_thread, receive_thread, cmd_thread;
    pthread_create(&send_thread, NULL, send_thread_func, NULL);
    pthread_create(&receive_thread, NULL, receive_thread_func, NULL);
    pthread_create(&cmd_thread, NULL, cmd_thread_func, NULL);

    pthread_join(send_thread, NULL);
    pthread_join(receive_thread, NULL);
    pthread_join(cmd_thread, NULL);

    nn_shutdown(sender_socket, 0);
    nn_shutdown(receiver_socket, 0);
    return 0;
}