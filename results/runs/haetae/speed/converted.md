# Speed Evaluation
## Signature Schemes
| scheme | implementation | key generation [cycles] | sign [cycles] | verify [cycles] |
| ------ | -------------- | ----------------------- | ------------- | --------------- |
| haetae2 (100 executions) | m4f | AVG: 5,061,784 <br /> MIN: 903,681 <br /> MAX: 20,333,396 | AVG: 38,018,344 <br /> MIN: 6,618,562 <br /> MAX: 177,197,020 | AVG: 838,410 <br /> MIN: 838,201 <br /> MAX: 838,661 |
| haetae2 (100 executions) | m4fstack | AVG: 11,505,388 <br /> MIN: 1,203,561 <br /> MAX: 33,360,239 | AVG: 161,304,895 <br /> MIN: 38,124,516 <br /> MAX: 599,388,127 | AVG: 861,242 <br /> MIN: 860,923 <br /> MAX: 861,623 |
| haetae2 (100 executions) | ref | AVG: 8,485,602 <br /> MIN: 1,224,643 <br /> MAX: 52,050,259 | AVG: 58,469,168 <br /> MIN: 11,254,907 <br /> MAX: 280,111,107 | AVG: 1,090,269 <br /> MIN: 1,090,024 <br /> MAX: 1,090,485 |
| haetae3 (100 executions) | m4f | AVG: 9,422,127 <br /> MIN: 1,702,480 <br /> MAX: 41,008,150 | AVG: 47,398,513 <br /> MIN: 10,217,665 <br /> MAX: 372,684,999 | AVG: 1,581,201 <br /> MIN: 1,580,858 <br /> MAX: 1,581,513 |
| haetae3 (100 executions) | m4fstack | AVG: 24,273,653 <br /> MIN: 2,345,458 <br /> MAX: 118,988,992 | AVG: 224,962,561 <br /> MIN: 71,736,663 <br /> MAX: 1,000,502,760 | AVG: 1,759,339 <br /> MIN: 1,758,733 <br /> MAX: 1,759,969 |
| haetae3 (100 executions) | ref | AVG: 14,002,440 <br /> MIN: 2,232,802 <br /> MAX: 86,488,399 | AVG: 79,252,075 <br /> MIN: 17,206,732 <br /> MAX: 265,692,302 | AVG: 1,966,599 <br /> MIN: 1,966,281 <br /> MAX: 1,966,997 |
| haetae5 (100 executions) | m4f | AVG: 10,655,084 <br /> MIN: 2,205,272 <br /> MAX: 41,193,015 | AVG: 72,212,456 <br /> MIN: 12,631,669 <br /> MAX: 338,132,597 | AVG: 2,053,876 <br /> MIN: 2,053,527 <br /> MAX: 2,054,253 |
| haetae5 (100 executions) | m4fstack | AVG: 11,777,313 <br /> MIN: 3,355,698 <br /> MAX: 36,080,193 | AVG: 325,136,484 <br /> MIN: 96,341,532 <br /> MAX: 1,290,660,866 | AVG: 2,267,474 <br /> MIN: 2,266,721 <br /> MAX: 2,268,102 |
| haetae5 (100 executions) | ref | AVG: 12,661,926 <br /> MIN: 2,883,213 <br /> MAX: 50,300,472 | AVG: 100,559,058 <br /> MIN: 21,074,017 <br /> MAX: 344,712,605 | AVG: 2,429,293 <br /> MIN: 2,428,986 <br /> MAX: 2,429,757 |
