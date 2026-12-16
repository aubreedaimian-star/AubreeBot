#pragma once
typedef int gpio_num_t;
enum { GPIO_MODE_INPUT_OUTPUT = 3 };
void gpio_set_level(gpio_num_t, int); int gpio_get_level(gpio_num_t); inline int gpio_set_direction(gpio_num_t,int){return 0;} inline int gpio_input_enable(gpio_num_t){return 0;}
