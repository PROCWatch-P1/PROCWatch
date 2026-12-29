/* Demo and test helper: burns one CPU until it receives a signal. */
int main(void)
{
    volatile unsigned long x = 0;
    for (;;)
        x++;
}
