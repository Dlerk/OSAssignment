#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

/* these may be any values >= 0 */
#define NUMBER_OF_CUSTOMERS 5
#define NUMBER_OF_RESOURCES 3

/* state */
#define True 1
#define False 0
#define OUT_OF_NEEDED -1
#define NO_AVAILABLE_RESOURCES -2
#define CANNOT_RELEASE_EXCESS_RESOURCES -3
#define NOT_SAFE 400
#define SAFE 200

/* the available amount of each resource */
int available[NUMBER_OF_RESOURCES];

/*the maximum demand of each customer */
int maximum[NUMBER_OF_CUSTOMERS][NUMBER_OF_RESOURCES];

/* the amount currently allocated to each customer */
int allocation[NUMBER_OF_CUSTOMERS][NUMBER_OF_RESOURCES];

/* the remaining need of each customer */
int need[NUMBER_OF_CUSTOMERS][NUMBER_OF_RESOURCES];

/* process function */

/**
 * @brief show the available resources
 */
void show_available()
{
    printf("\tAvailable: ");
    for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
    {
        printf("%d ", available[i]);
    }
    printf("\n");
}

/**
 * @brief check the safe of current allocation operation
 * @return the state code of this allocation operation
 *      - NOT_SAFE: this allocation operation is not safe, deny
 *      - SAFE: this allocation operation is safe, accept
 */
int safe_check()
{
    // step 1
    int work[NUMBER_OF_RESOURCES];
    int finish[NUMBER_OF_CUSTOMERS];

    memcpy(work, available, sizeof(available));
    memset(finish, False, sizeof(finish));

    // step 2
    int accept;
    for (int i = 0; i < NUMBER_OF_CUSTOMERS; i++)
    {
        accept = 0;
        for (int j = 0; j < NUMBER_OF_RESOURCES; j++)
        {
            if (finish[i] == False && need[i][j] <= work[j])
            {
                /* step 3 */
                accept++;
                // if all resources can allocate, accept this process
                if (accept == NUMBER_OF_RESOURCES)
                {
                    for (int k = 0; k < NUMBER_OF_CUSTOMERS; k++)
                    {
                        work[k] += allocation[i][k];
                    }
                    finish[i] = True;
                    // refind from process-0
                    i = 0;
                }
            }
        }
    }

    /* step 4 */
    for (int i = 0; i < NUMBER_OF_CUSTOMERS; i++)
    {
        if (finish[i] == False)
        {
            return NOT_SAFE;
        }
    }

    return SAFE;
}

/**
 * @brief request resouces for target customer
 *
 * @param customer_num the identification numebr of customer
 * @param request the request resources amounts of each type
 *
 * @return the state of request operation
 *      - OUT_OF_NEEDED: the request is more than customer need
 *      - NO_AVAILABLE_RESOURCES: the request resource is less than request
 *      - NOT_SAFE: the request operation is not safe, requeset is denied
 *      - SAFE: the  request operation is safe, success to requset resources
 */
int request_resources(int customer_num, int request[])
{
    /* step 1 */
    for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
    {
        if (request[i] > need[customer_num][i])
        {
            return OUT_OF_NEEDED;
        }
    }

    /* step 2 */
    for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
    {
        if (request[i] > available[i])
        {
            return NO_AVAILABLE_RESOURCES;
        }
    }

    /* allocate resources */
    for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
    {
        available[i] -= request[i];
        allocation[customer_num][i] += request[i];
        need[customer_num][i] -= request[i];
    }

    /* check safe */
    if (safe_check() == NOT_SAFE)
    {
        for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
        {
            available[i] += request[i];
            allocation[customer_num][i] -= request[i];
            need[customer_num][i] += request[i];
        }
        return NOT_SAFE;
    }

    return SAFE;
}

/**
 * @brief release resouces for target customer
 *
 * @param customer_num the identification numebr of customer
 * @param request the release resources amounts of each type
 *
 * @return the state of request operation
 *      - CANNOT_RELEASE_EXCESS_RESOURCES: customer not have so many resources
 *      - SAFE: the release operation is safe, success to release resources
 */
int release_resources(int customer_num, int release[])
{
    for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
    {
        available[i] += release[i];
        allocation[customer_num][i] -= release[i];
        need[customer_num][i] += release[i];
        // check the number of resources held
        if (allocation[customer_num][i] < 0)
        {
            // not have so many resources, backtrack
            for (int j = 0; j < i; j++)
            {
                available[j] -= release[j];
                allocation[customer_num][j] += release[j];
                need[customer_num][j] -= release[j];
            }
            return CANNOT_RELEASE_EXCESS_RESOURCES;
        }
    }
    return SAFE;
}

int main(int argc, char* argv[])
{
    // init
    for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
    {
        available[i] = atoi(argv[i + 1]);
    }
    for (int i = 0; i < NUMBER_OF_CUSTOMERS; i++)
    {
        for (int j = 0; j < NUMBER_OF_RESOURCES; j++)
        {
            scanf("%d", &maximum[i][j]);
        }
    }
    memcpy(need, maximum, sizeof(maximum));

    // main loop
    while (1)
    {
        printf("> ");
        // read command
        char* cmd;
        scanf("%s", cmd);

        // execute command
        if (cmd[0] == 'R' && (cmd[1] == 'Q' || cmd[1] == 'L'))
        {
            int customer_num;
            int request[NUMBER_OF_RESOURCES];
            scanf("%d", &customer_num);
            for (int i = 0; i < NUMBER_OF_RESOURCES; i++)
            {
                scanf("%d", &request[i]);
            }

            // execute command
            int state = 0;
            switch (cmd[1])
            {
            case 'Q': state = request_resources(customer_num, request); break;
            case 'L': state = release_resources(customer_num, request); break;
            }

            if (state == SAFE)
            {
                printf("$[INFO]: Accept the command.\n");
            }
            else if (state == NOT_SAFE)
            {
                printf("![ERROR]: Deny the command!Operation not safe.\n");
            }
            else if (state == OUT_OF_NEEDED)
            {
                printf("![ERROR]: Deny the command!Request out of the needed.\n");
            }
            else if (state == NO_AVAILABLE_RESOURCES)
            {
                printf("![ERROR]: Deny the command!Request has not available resources.\n");
            }
            else if (state == CANNOT_RELEASE_EXCESS_RESOURCES)
            {
                printf("![ERROR]: Deny the command!Can not release excess resources.\n");
            }
        }
        else if (!strcmp(cmd, "*"))
        {
            show_available();
        }
        else
        {
            printf("![ERROR]: `%s` is a error command!\n", cmd);
        }
    }

    return 0;
}