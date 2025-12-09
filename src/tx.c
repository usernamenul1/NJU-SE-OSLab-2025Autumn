#include <string.h>
#include <pthread.h>
#include "tx.h"
#include "protocol.h"
#include "node.h"
#include "utils.h"
#include "account.h"

pthread_mutex_t tx_lock;

extern Message msg_queue[];
extern int msg_queue_tail;
extern pthread_mutex_t msg_queue_mutex;
extern pthread_cond_t msg_queue_cond;

#define MSG_QUEUE_SIZE 100

int tx_cnt;
Tx txs[MAX_TXS];

int serialize_tx(const Tx *tx, unsigned char *buffer, size_t buffer_size) {
    if (buffer_size < sizeof(Tx)) {
        return -1;
    }
    memcpy(buffer, tx, sizeof(Tx));
    return 0;
}

int deserialize_tx(const unsigned char *buffer, Tx *tx) {
    memcpy(tx, buffer, sizeof(Tx));
    return 0;
}

void show_tx(const Tx *tx) {
    printf(" -  id   : %d\n", tx->id);
    printf(" -  from : %s\n", tx->from);
    printf(" -  to   : %s\n", tx->to);
    printf(" -  value: %d\n", tx->value);
    printf(" -  fee  : %d\n", tx->fee);
    printf(" -  sig  : %s\n", tx->signature);
}

int sign_tx(const Tx *tx, char *signature, size_t signature_len) {
    char buffer[2*PUB_SIZE+20];
    snprintf(buffer, sizeof(buffer), "%u|%s|%s|%d|%d", tx->id, tx->from, tx->to, tx->value, tx->fee);
    if (sign_message(prv_local, buffer, signature, signature_len) < 0) {
        return -1;
    }
    return 0;
}

int verify_tx_signature(const Tx *tx) {
    if (strcmp(tx->from, COIN_BASE) == 0) {
        return 1;
    }
    char buffer[2*PUB_SIZE+20];
    snprintf(buffer, sizeof(buffer), "%u|%s|%s|%d|%d", tx->id, tx->from, tx->to, tx->value, tx->fee);
    return verify_signature(tx->from, buffer, tx->signature);
}

int send_tx(const Tx *tx) {
    Message msg;
    msg.type = TX_BROADCAST;
    serialize_tx(tx, msg.content, sizeof(msg.content));
    
    pthread_mutex_lock(&msg_queue_mutex);
    msg_queue[msg_queue_tail] = msg;
    msg_queue_tail = (msg_queue_tail + 1) % MSG_QUEUE_SIZE;
    pthread_cond_signal(&msg_queue_cond);
    pthread_mutex_unlock(&msg_queue_mutex);
    
    return 0;
}

int add_tx(const Tx *tx) {
    if (tx_cnt == MAX_TXS) {
        return -1;
    }
    
    // 验证交易签名
    if (verify_tx_signature(tx) != 1) {
        return -1;
    }
    
    // 检查交易是否已存在（避免重复添加）
    for (int i = 0; i < tx_cnt; i++) {
        if (strcmp(txs[i].from, tx->from) == 0 &&
            strcmp(txs[i].to, tx->to) == 0 &&
            txs[i].value == tx->value &&
            strcmp(txs[i].signature, tx->signature) == 0) {
            return 1; // 交易已存在
        }
    }
    
    // 添加交易到本地列表
    memcpy(&txs[tx_cnt], tx, sizeof(Tx));
    tx_cnt++;
    
    return 0; // 成功添加新交易

}