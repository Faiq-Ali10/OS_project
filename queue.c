/*
 * ============================================================
 * Project : Hospital Patient Triage & Bed Allocator
 * File    : queue.c
 * Group   : My Group
 * Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
 * Date    : 2026-02-07
 * Purpose : Priority Queue Management
 * Compile : Included in admissions.c compilation
 * ============================================================
 */

#include <stdio.h>
#include <string.h>

#define MAX_PATIENTS 100

struct Patient queue[MAX_PATIENTS];
int rear = -1;

void enqueue(struct Patient p)
{
    rear++;
    queue[rear] = p;

    for (int i = 0; i < rear; i++)
    {
        for (int j = i + 1; j <= rear; j++)
        {
            if (queue[j].priority < queue[i].priority)
            {
                struct Patient temp = queue[i];
                queue[i] = queue[j];
                queue[j] = temp;
            }
        }
    }
}

struct Patient dequeue()
{
    struct Patient p = queue[0];

    for (int i = 0; i < rear; i++)
    {
        queue[i] = queue[i + 1];
    }

    rear--;

    return p;
}

int isEmpty()
{
    return (rear == -1);
}
