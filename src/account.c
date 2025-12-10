#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include "account.h"
#include "tx.h"
#include "protocol.h"
#include "node.h"
#include "utils.h"

pthread_mutex_t account_lock;
int account_cnt;
Account accounts[MAX_ACCOUNTS];

int serialize_account(const Account *account, unsigned char *buffer, size_t buffer_size) {
    if (buffer_size < sizeof(Account)) {
        return -1;
    }
    memcpy(buffer, account, sizeof(Account));
    return 0;
}

int deserialize_account(const unsigned char *buffer, Account *account) {
    memcpy(account, buffer, sizeof(Account));
    return 0;
}

void show_account(Account *account) {
    printf(" -  [%s]:%d\n", account->pub, account->balance);
}

// 辅助函数：查找或创建账户
static Account* find_or_create_account(const char *pub) {
    // 查找现有账户
    for (int i = 0; i < account_cnt; i++) {
        if (strcmp(accounts[i].pub, pub) == 0) {
            return &accounts[i];
        }
    }
    
    // 创建新账户
    if (account_cnt < MAX_ACCOUNTS) {
        snprintf(accounts[account_cnt].pub, PUB_SIZE, "%s", pub);
        accounts[account_cnt].balance = 0;
        account_cnt++;
        return &accounts[account_cnt - 1];
    }
    
    return NULL;
}

int eval_tx_to_account(const Tx *tx) {
    // 处理 to 账户（加款）
    Account *to_account = find_or_create_account(tx->to);
    if (to_account == NULL) {
        return -1;
    }
    to_account->balance += tx->value;
    
    // 如果不是 coinbase 交易，处理 from 账户（扣款 + 手续费）
    if (strcmp(tx->from, COIN_BASE) != 0) {
        Account *from_account = find_or_create_account(tx->from);
        if (from_account == NULL) {
            return -1;
        }
        from_account->balance -= tx->value;
        from_account->balance -= tx->fee;
    }
    
    return 0;
}