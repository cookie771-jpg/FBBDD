#include "utils.h"
#include <stdio.h>
#include <stdbool.h>
#include <string.h>

int no_deleted_registers = NO_DELETED_REGISTERS;

void replaceExtensionByIdx(const char *fileName, char *indexName)
{
    char *name;
    strcpy(indexName, fileName);
    name = strrchr(indexName, '.');
    if (name != NULL)
    {
        *name = '\0';
    }
    strcat(indexName, ".idx");
}

bool createTable(const char *tableName)
{
    FILE *f;
    int numero = -1;
    f = fopen(tableName, "rb");
    if (f != NULL)
    {
        fclose(f);
        return true;
    }

    f = fopen(tableName, "wb");
    if (f == NULL)
    {
        return false;
    }

    fwrite(&numero, sizeof(int), 1, f);

    fclose(f);
    return true;
}

bool createIndex(const char *indexName)
{
    FILE *f;
    int numero = -1;
    f = fopen(indexName, "rb");
    if (f != NULL)
    {
        fclose(f);
        return true;
    }

    f = fopen(indexName, "wb");
    if (f == NULL)
    {
        return false;
    }

    fwrite(&numero, sizeof(int), 1, f);
    fwrite(&numero, sizeof(int), 1, f);

    fclose(f);
    return true;
}

void printnode(size_t _level, size_t level,
               FILE *indexFileHandler, int node_id, char side)
{
    Node nodo;
    long posicion = INDEX_HEADER_SIZE + node_id * sizeof(Node);
    size_t i;

    fseek(indexFileHandler, posicion, SEEK_SET);
    fread(&nodo, sizeof(Node), 1, indexFileHandler);

    for (i = 0; i < _level; i++)
    {
        printf(" ");
    }

    printf("%c %.4s (%d): %d\n", side, nodo.book_id, node_id, nodo.offset);

    if (nodo.left != -1 && _level < level)
    {
        printnode(_level + 1, level, indexFileHandler, nodo.left, 'l');
    }
    if (nodo.right != -1 && _level < level)
    {
        printnode(_level + 1, level, indexFileHandler, nodo.right, 'r');
    }

    return;
}

void printTree(size_t level, const char *indexName)
{
    FILE *f;
    int raiz;

    f = fopen(indexName, "rb");
    if (f == NULL)
    {
        printf("Error en la funcion printTree\n");
        return;
    }
    fread(&raiz, sizeof(int), 1, f);

    if (raiz == -1)
    {
        printf("El árbol está vacío\n");
        fclose(f);
        return;
    }

    printnode(0, level, f, raiz, ' ');
    fclose(f);

    return;
}

bool findKey(const char *book_id, const char *indexName,
             int *nodeIDOrDataOffset)
{
    FILE *f;
    int root;
    Node n;
    int current;
    int last;
    int cmp;
    long pos;
    f = fopen(indexName, "rb");
    if (f == NULL)
    {
        return false;
    }

    fread(&root, sizeof(int), 1, f);

    if (root == -1)
    {
        *nodeIDOrDataOffset = -1;
        fclose(f);
        return false;
    }

    current = root;
    while (current != -1)
    {
        pos = INDEX_HEADER_SIZE + current * sizeof(Node);
        fseek(f, pos, SEEK_SET);
        fread(&n, sizeof(Node), 1, f);
        last=current;
        cmp = strncmp(book_id, n.book_id, PK_SIZE);
        if (cmp == 0) /*compara si coincide*/
        {
            *nodeIDOrDataOffset = n.offset;
            fclose(f);
            return true;
        }
        else if (cmp < 0)
        {
            current = n.left;
        }
        else
        {
            current = n.right;
        }
    }
    *nodeIDOrDataOffset = last;
    fclose(f);
    return false;
}
bool addIndexEntry(char *book_id, int bookOffset, char const *indexName)
{
    FILE *f;
    int root;            /* nodo raiz */
    int deleted;         /* primer nodo borrado (-1 si no hay) */
    int current;         /* nodo que se esta mirando al bajar */
    int parent = -1;     /* ultimo nodo visitado */
    int cmp;
    int side = 0;        /* 0 = el nuevo va a la izquierda, 1 = a la derecha */
    int new_id;          /* id donde se guarda el nodo nuevo */
    int next_deleted;    /* siguiente nodo borrado (para la cabecera) */
    long pos;
    long file_size;
    Node n;              /* nodo que se lee */
    Node nuevo;          /* nodo que se crea */

    f = fopen(indexName, "r+b");
    if (f == NULL)
    {
        printf("Error: no se pudo abrir el indice %s\n", indexName);
        return false;
    }

    if (fread(&root, sizeof(int), 1, f) != 1 ||
        fread(&deleted, sizeof(int), 1, f) != 1)
    {
        printf("Error: cabecera del indice incorrecta\n");
        fclose(f);
        return false;
    }

    /* 1) Buscar el punto de insercion (y detectar claves repetidas) */
    current = root;
    while (current != -1)
    {
        pos = INDEX_HEADER_SIZE + current * sizeof(Node);
        fseek(f, pos, SEEK_SET);
        if (fread(&n, sizeof(Node), 1, f) != 1)
        {
            printf("Error: no se pudo leer el nodo %d\n", current);
            fclose(f);
            return false;
        }
        cmp = strncmp(book_id, n.book_id, PK_SIZE);
        if (cmp == 0)
        {
            printf("Error: la clave %.4s ya existe\n", book_id);
            fclose(f);
            return false;
        }
        parent = current;
        if (cmp < 0)
        {
            side = 0;
            current = n.left;
        }
        else
        {
            side = 1;
            current = n.right;
        }
    }

    /* 2) Decidir donde se guarda el nodo nuevo */
    next_deleted = deleted;
    if (deleted != -1)
    {
        /* reutilizar el primer nodo borrado: su campo left guarda el siguiente */
        new_id = deleted;
        pos = INDEX_HEADER_SIZE + new_id * sizeof(Node);
        fseek(f, pos, SEEK_SET);
        if (fread(&n, sizeof(Node), 1, f) != 1)
        {
            printf("Error: no se pudo leer el nodo borrado %d\n", new_id);
            fclose(f);
            return false;
        }
        next_deleted = n.left;
    }
    else
    {
        /* ampliar el fichero: el id nuevo es el numero de nodos actual */
        fseek(f, 0, SEEK_END);
        file_size = ftell(f);
        new_id = (int)((file_size - INDEX_HEADER_SIZE) / sizeof(Node));
    }

    /* 3) Escribir el nodo nuevo */
    memset(&nuevo, 0, sizeof(Node));
    memcpy(nuevo.book_id, book_id, PK_SIZE);
    nuevo.left = -1;
    nuevo.right = -1;
    nuevo.parent = parent;
    nuevo.offset = bookOffset;
    pos = INDEX_HEADER_SIZE + new_id * sizeof(Node);
    fseek(f, pos, SEEK_SET);
    fwrite(&nuevo, sizeof(Node), 1, f);

    /* 4) Enlazar con el padre, o fijar la raiz si el arbol estaba vacio */
    if (parent == -1)
    {
        fseek(f, 0, SEEK_SET);
        fwrite(&new_id, sizeof(int), 1, f);
    }
    else
    {
        pos = INDEX_HEADER_SIZE + parent * sizeof(Node);
        fseek(f, pos, SEEK_SET);
        fread(&n, sizeof(Node), 1, f);
        if (side == 0)
            n.left = new_id;
        else
            n.right = new_id;
        fseek(f, pos, SEEK_SET);
        fwrite(&n, sizeof(Node), 1, f);
    }

    /* 5) Actualizar la cadena de borrados en la cabecera */
    fseek(f, sizeof(int), SEEK_SET);
    fwrite(&next_deleted, sizeof(int), 1, f);

    fclose(f);
    return true;
}




bool addTableEntry(Book * book, const char * tableName, const char * indexName)
{
    FILE *f = NULL;
    int data = 0;
    int offset = 0;
    int bookOffset = 0;
    int lenTitle = 0;

    if (book == NULL || tableName == NULL || indexName == NULL || book->title == NULL) {
        printf("ERROR: an argument is invalid\n");
        return false;
    }

    if (findKey(book->book_id, indexName, &offset) == true) {
        printf("The information has already been added\n");
        return false;
    }

    if (!(f = fopen(tableName, "r+b"))) {
        printf("ERROR: can't open the file\n");
        return false;
    }

    lenTitle = strlen(book->title);

    if (fread(&data, sizeof(int), 1, f) != 1) {
        if (fclose(f) != 0) {
            return false;
        }
        return false;
    }

    if (data == -1) { /* No hay borrados */
        if (fseek(f, 0, SEEK_END) != 0) {
            if (fclose(f) != 0) {
                return false;
            }
            return false;
        }

        bookOffset = ftell(f);

        if (bookOffset == -1) {
            if (fclose(f) != 0) {
                return false;
            }
            return false;
        }
    }

    else { /* Hay borrados */
        int actualOffset = 0; /* actual borrado */
        int nextOffset = 0; /* siguiente borrado */
        int deletedLen = 0; /* longitud del registro borrado */

        int remaining = 0; /* bytes */
        
        int newDeletedOffset = 0;
        int newDeletedLen = 0;

        while (data != -1) {
            if (fseek(f, data, SEEK_SET) != 0) {
                fclose(f);
                return false;
            }

            /* Leemos el puntero al siguiente borrado */
            if (fread(&nextOffset, sizeof(int), 1, f) != 1) {
                if (fclose(f) != 0) {
                    return false;
                }
                return false;
            }

            /* Leemos la longitud del registro borrado */
            if (fread(&deletedLen, sizeof(int), 1, f) != 1) {
                if (fclose(f) != 0) {
                    return false;
                }
                return false;
            }

            remaining = deletedLen - lenTitle;

            if (remaining == 0) {

                bookOffset = data;

                /* Eliminamos el hueco de la lista */
                if (fseek(f, actualOffset, SEEK_SET) != 0) {
                    if (fclose(f) != 0) {
                        return false;
                    }
                    return false;
                }

                if (fwrite(&nextOffset, sizeof(int), 1, f) != 1) {
                    if (fclose(f) != 0) {
                        return false;
                    }
                    return false;
                }
                break;
            }

            else if (remaining >= PK_SIZE + (int)sizeof(int)) {

                bookOffset = data;

                /* Calculamos el nuevo registro borrado */
                newDeletedOffset = data + PK_SIZE + sizeof(int) + lenTitle;

                newDeletedLen = remaining - PK_SIZE - sizeof(int);

                /* Escribimos el nuevo registro borrado */
                if (fseek(f, newDeletedOffset, SEEK_SET) != 0) {
                    if (fclose(f) != 0) {
                        return false;
                    }
                    return false;
                }

                if (fwrite(&nextOffset, sizeof(int), 1, f) != 1) {
                    if (fclose(f) != 0) {
                        return false;
                    }
                    return false;
                }

                if (fwrite(&newDeletedLen, sizeof(int), 1, f) != 1) {
                    if (fclose(f) != 0) {
                        return false;
                    }
                    return false;
                }

                /* Actualizamos el puntero anterior */
                if (fseek(f, actualOffset, SEEK_SET) != 0) {
                    if (fclose(f) != 0) {
                        return false;
                    }
                    return false;
                }

                if (fwrite(&newDeletedOffset, sizeof(int), 1, f) != 1) {
                    if (fclose(f) != 0) {
                        return false;
                    }
                    return false;
                }

                break;
            }

            actualOffset = data;
            data = nextOffset;
        }

        if (data == -1) {

            if (fseek(f, 0, SEEK_END) != 0) {
                if (fclose(f) != 0) {
                    return false;
                }
                return false;
            }

            bookOffset = ftell(f);

            if (bookOffset == -1) {
                if (fclose(f) != 0) {
                    return false;
                }
                return false;
            }
        }
    }

    if (fseek(f, bookOffset, SEEK_SET) != 0) {
        if (fclose(f) != 0) {
            return false;
        }
        return false;
    }

    /* Escribimos la clave primaria */
    if (fwrite(book->book_id, PK_SIZE, 1, f) != 1) {
        if (fclose(f) != 0) {
            return false;
        }
        return false;
    }

    /* Escribimos la longitud del titulo */
    if (fwrite(&lenTitle, sizeof(int), 1, f) != 1) {
        if (fclose(f) != 0) {
            return false;
        }
        return false;
    }

    /* Escribimos el titulo */
    if (fwrite(book->title, 1, lenTitle, f) != (size_t)lenTitle) {
        if (fclose(f) != 0) {
            return false;
        }
        return false;
    }

    if (fclose(f) != 0) {
        return false;
    }

    if (addIndexEntry(book->book_id, bookOffset, indexName) == false) {
        return false;
    }

    return true;
}