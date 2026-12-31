# Keep programs on GitHub

Fetch a repository, send your changes and see what is different, without leaving MMBasic.

```text
> GIT CLONE "TomSchimana/mmb4m-tests"
> CHDIR "mmb4m-tests"
> GIT STATUS
```

| Command | What it does |
| --- | --- |
| `GIT CLONE "owner/repo"` | brings a repository into a new folder. Its name stands in the address, `github.com/owner/repo` |
| `GIT PULL` | fetches what is new. A file changed on both sides stays, and the other version lies beside it as `.remote` |
| `GIT STATUS` | lists what you have changed, without the network |
| `GIT PUSH message$` | sends your changes with a message |
| `GIT LOG` | the last ten changes, `GIT LOG 30` more |

![Between your folder and GitHub, GIT CLONE and GIT PULL bring files to you, GIT PUSH sends them back](images/git.webp)

These are the commands of the Colour Maximite 2, so a folder made there works here. They speak to GitHub only. If you know `git` from the shell, `!git status` works in any folder that `git` itself has cloned.

> [!TIP]
> Without a token GitHub answers **60 requests an hour**, and a clone needs one for each file. For anything larger set up a token as well.

## Send changes

`GIT PUSH` and private repositories need a token, a password made for one purpose:

1. On GitHub open **Settings → Developer settings → Personal access tokens** and make one that may read and write the contents of your repository.
2. Put it into the file `git-token` in [MMBasic's folder](your-files.md), alone on the first line.
3. Make the file readable for you alone:

   ```sh
   chmod 600 ~/.config/mmbasic/git-token
   ```

> [!WARNING]
> Never write a token into a program. Whoever gets the program gets your repositories.

Files keep the line endings they have in the repository.
