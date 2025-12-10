#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <openssl/sha.h>
#include "block.h"
#include "node.h"
#include "account.h"
#include "protocol.h"

#define MSG_QUEUE_SIZE 100

// 前向声明
int check(const unsigned char *buffer, const int difficulty);

extern Message msg_queue[];
extern int msg_queue_tail;
extern pthread_mutex_t msg_queue_mutex;
extern pthread_cond_t msg_queue_cond;

int difficulty;

pthread_mutex_t block_lock;
int block_cnt = 1;
Block blocks[MAX_BLOCKS] = {
    {
        .head.version = "bc2025",
        .head.prevHash = "#",
        .head.merkleRoot = "#",
        .head.difficulty = 0,
        .head.nonce = 0,
        .body.tx_cnt = 0,
        .body.txs = {{0}}
    }
};

int serialize_block(const Block *block, unsigned char *buffer, size_t buffer_size) {
    if (buffer_size < sizeof(Block)) {
        return -1;
    }
    memcpy(buffer, block, sizeof(Block));
    return 0;
}

int deserialize_block(const unsigned char *buffer, Block *block) {
    memcpy(block, buffer, sizeof(Block));
    return 0;
}

void show_block(const Block *block) {
    printf(" -  version    : %s\n", block->head.version);
    printf(" -  prevHash   : %s\n", block->head.prevHash);
    printf(" -  difficulty : %d\n", block->head.difficulty);
    printf(" -  nonce      : %d\n", block->head.nonce);
    printf(" -  merkleRoot : %s\n", block->head.merkleRoot);
    printf(" -  tx_cnt     : %d\n", block->body.tx_cnt);
}

int hash_tx(const Tx *tx, unsigned char *output, size_t output_len) {
    if (output_len < SHA256_DIGEST_LENGTH) {
        return -1;
    }
    char buffer[2*PUB_SIZE+SIG_SIZE+20];
    snprintf(buffer, sizeof(buffer), "%d|%s|%s|%s|%d", tx->id, tx->from, tx->to, tx->signature, tx->value);
    SHA256((unsigned char*)buffer, strlen(buffer), output);
    return 0;
}

int merkle_tree_root(const Tx *block_txs, const int block_tx_cnt, char *output, size_t output_len) {
    unsigned char hashes[MAX_BLOCK_TXS][SHA256_DIGEST_LENGTH];
    unsigned char temp[2 * SHA256_DIGEST_LENGTH];
    
    for (int i = 0; i < MAX_BLOCK_TXS; i++) {
        if (i < block_tx_cnt) {
            hash_tx(&block_txs[i], hashes[i], SHA256_DIGEST_LENGTH);
        } else {
            // 空交易计算空串的哈希
            SHA256((const unsigned char *)"", 0, hashes[i]);
        }
    }
    
    int level_size = MAX_BLOCK_TXS;
    while (level_size > 1) {
        for (int i = 0; i < level_size / 2; i++) {
            memcpy(temp, hashes[2 * i], SHA256_DIGEST_LENGTH);
            memcpy(temp + SHA256_DIGEST_LENGTH, hashes[2 * i + 1], SHA256_DIGEST_LENGTH);
            SHA256(temp, 2 * SHA256_DIGEST_LENGTH, hashes[i]);
        }
        level_size /= 2;
    }
    
    base64_encode(hashes[0], SHA256_DIGEST_LENGTH, output, output_len);
    return 0;
}

int verify_block(const Block *block) {
    // 验证 Merkle Root
    char computed_root[HASH_SIZE];
    merkle_tree_root(block->body.txs, block->body.tx_cnt, computed_root, HASH_SIZE);
    if (strcmp(computed_root, block->head.merkleRoot) != 0) {
        return 0;
    }
    
    // 验证区块哈希满足难度要求
    unsigned char hash[SHA256_DIGEST_LENGTH];
    hash_block(block, hash, SHA256_DIGEST_LENGTH);
    if (!check(hash, block->head.difficulty)) {
        return 0;
    }
    
    return 1;
}

int send_block(const Block *block) {
    Message msg;
    msg.type = BLOCK_BROADCAST;
    serialize_block(block, msg.content, sizeof(msg.content));
    
    pthread_mutex_lock(&msg_queue_mutex);
    msg_queue[msg_queue_tail] = msg;
    msg_queue_tail = (msg_queue_tail + 1) % MSG_QUEUE_SIZE;
    pthread_cond_signal(&msg_queue_cond);
    pthread_mutex_unlock(&msg_queue_mutex);
    
    return 0;
}

int add_block(const Block *block) {
    if (block_cnt == MAX_BLOCKS) {
        return -1;
    }
    
    // 验证区块
    if (verify_block(block) != 1) {
        return -1;
    }
    
    // 利用区块中的交易更新账户状态
    for (int i = 0; i < block->body.tx_cnt; i++) {
        eval_tx_to_account(&block->body.txs[i]);
    }

    // 从本地交易列表中删除已打包的交易
    for (int i = 0; i < block->body.tx_cnt; i++) {
        for (int j = 0; j < tx_cnt; j++) {
            if (txs[j].id == block->body.txs[i].id) {
                for (int k = j; k < tx_cnt - 1; k++) {
                    memcpy(&txs[k], &txs[k+1], sizeof(Tx));
                }
                tx_cnt--;
                j--;
            }
        }
    }
    
    // 添加区块到本地链
    memcpy(&blocks[block_cnt], block, sizeof(Block));
    block_cnt++;
    
    return 0;
}

int pack_txs_to_block(Block *block) {
    snprintf(block->head.version, 10, "bc2025");
    
    // 设置前一个区块的哈希
    if (block_cnt > 0) {
        unsigned char prev_hash[SHA256_DIGEST_LENGTH];
        hash_block(&blocks[block_cnt - 1], prev_hash, SHA256_DIGEST_LENGTH);
        base64_encode(prev_hash, SHA256_DIGEST_LENGTH, block->head.prevHash, HASH_SIZE);
    } else {
        snprintf(block->head.prevHash, HASH_SIZE, "#");
    }
    
    // 设置难度
    block->head.difficulty = difficulty;
    
    // 打包交易（最多 MAX_BLOCK_TXS - 1 笔，因为需要留一个位置给 coinbase）
    int pack_cnt = (tx_cnt < MAX_BLOCK_TXS - 1) ? tx_cnt : (MAX_BLOCK_TXS - 1);
    
    int total_fee = 0;
    for (int i = 0; i < pack_cnt; i++) {
        total_fee += txs[i].fee;
    }

    // 创建 coinbase 交易（矿工奖励固定为 10）
    Tx coinbase_tx;
    memset(&coinbase_tx, 0, sizeof(Tx));
    coinbase_tx.id = rand();
    coinbase_tx.value = 10 + total_fee;
    coinbase_tx.fee = 0;
    snprintf(coinbase_tx.from, PUB_SIZE, "%s", COIN_BASE);
    snprintf(coinbase_tx.to, PUB_SIZE, "%s", pub_local);
    snprintf(coinbase_tx.signature, SIG_SIZE, "%s", COIN_BASE);
    
    // coinbase 交易放在最开始
    memcpy(&block->body.txs[0], &coinbase_tx, sizeof(Tx));
    // 复制用户交易在 coinbase 之后
    for (int i = 0; i < pack_cnt; i++) {
        memcpy(&block->body.txs[i + 1], &txs[i], sizeof(Tx));
    }
    block->body.tx_cnt = pack_cnt + 1;
    
    // 计算 Merkle Root
    merkle_tree_root(block->body.txs, block->body.tx_cnt, block->head.merkleRoot, HASH_SIZE);
    
    // 挖矿
    mine_block(block);
    
    // 利用已打包的交易更新账户状态
    for (int i = 0; i < block->body.tx_cnt; i++) {
        eval_tx_to_account(&block->body.txs[i]);
    }
    
    // 从本地交易列表中删除已打包的交易
    for (int i = pack_cnt; i < tx_cnt; i++) {
        memcpy(&txs[i - pack_cnt], &txs[i], sizeof(Tx));
    }
    tx_cnt -= pack_cnt;
    
    // 添加区块到本地链
    memcpy(&blocks[block_cnt], block, sizeof(Block));
    block_cnt++;
    
    return 0;
}

int hash_block(const Block *block, unsigned char *output, size_t output_len) {
    if (output_len < SHA256_DIGEST_LENGTH) {
        return -1;
    }
    char buffer[2*HASH_SIZE+30];
    snprintf(buffer, sizeof(buffer), "%s|%s|%s|%d|%d", block->head.version, block->head.prevHash, block->head.merkleRoot, block->head.difficulty, block->head.nonce);
    SHA256((unsigned char*)buffer, strlen(buffer), output);
    return 0;
}

int check(const unsigned char *buffer, const int difficulty) {
    int l = (int)(difficulty/8);
    for (int i=0; i<l; ++i) {
        if (buffer[i]) {
            return 0;
        }
    }
    if ((difficulty % 8) && (buffer[l] >> (difficulty % 8))) {
        return 0;
    }
    return 1;
}

int mine_block(Block *block) {
    unsigned char buffer[SHA256_DIGEST_LENGTH];
    while (1){
        block->head.nonce = rand();
        hash_block(block, buffer, SHA256_DIGEST_LENGTH);
        if (check(buffer, block->head.difficulty)) {
            break;
        }
    }
    return 0;
}