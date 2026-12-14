# Hand-worked expected outputs

A uses preorder with null markers. B uses preorder then inorder. The independent check uses trimmed breadth-first order with internal null markers preserved.

| Input tree | A wire | B wire | Expected breadth-first output |
|---|---|---|---|
| Empty | `#` | `\|` | `#` |
| Leaf 42 | `42 # #` | `42\|42` | `42` |
| Root 8, children 3 and 10, right child of 3 is 6 | `8 3 # 6 # # 10 # #` | `8 3 6 10\|3 6 8 10` | `8 3 10 # 6` |
| Chain 0 → 1 → 2 through left links | `0 1 2 # # # #` | `0 1 2\|2 1 0` | `0 1 # 2` |
| Chain 0 → 1 → 2 through right links | `0 # 1 # 2 # #` | `0 1 2\|0 1 2` | `0 # 1 # 2` |
| Both signed 32-bit endpoints beneath root 0 | `0 -2147483648 # # 2147483647 # #` | `0 -2147483648 2147483647\|-2147483648 0 2147483647` | `0 -2147483648 2147483647` |
| Root 7, left child 7 | `7 7 # # #` | Reject duplicate-value input | `7 7` |
| Root 7, right child 7 | `7 # 7 # #` | Reject duplicate-value input | `7 # 7` |

The following malformed messages must raise the indicated diagnostic.

| Codec | Input | Expected diagnostic |
|---|---|---|
| A | Empty string | tree ended with unfilled slots |
| A | `8 #` | tree ended with unfilled slots |
| A | `# 9` | extra token after tree |
| A | `2147483648 # #`, `-2147483649 # #`, `1x # #` | invalid signed 32-bit integer |
| B | `1 1`, `1\|\|1` | expected one pair separator |
| B | `7 7\|7 7` | duplicate inorder value |
| B | `1 1\|1 2`, `1 3\|1 2`, `1 3 2\|2 1 3` | preorder root outside its inorder range |
| B | `1\|1 2` | preorder ended with unfilled ranges |
| B | `1 2\|1` | extra preorder value |
| B | `1\|#` | invalid signed 32-bit integer |

ASCII whitespace tests must reconstruct the leaf 42 in both formats. Both decoders must preserve the 100,000-node left chain and reject the supplied 100,001-node inputs. Both accept a valid padded empty-tree stream at exactly 4,000,000 bytes and reject it with one extra byte.
