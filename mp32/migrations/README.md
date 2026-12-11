# Que es un indice en SQL?
Ejemplo: <br>
**CREATE INDEX IF NOT EXISTS idx_user_albums_album_id ON user_albums (album_id);** <br> <br>
Esa instrucción crea un índice llamado idx_user_albums_album_id en la columna album_id de la tabla user_albums (solo si no existe ya) para encontrar rápido qué usuarios tienen guardado un álbum específico.
Imagina que user_albums es una tabla intermedia que conecta usuarios con álbumes de música:

| Ubicación interna (Fila) | user_id | album_id | fecha_agregado |
| ------------------------ | ------- | -------- | -------------- |
|Fila 1					   |    10	 |    50	| 2026-01-10     |
|Fila 2					   |    25   |    12	| 2026-01-11     |
|Fila 3					   |    8    | 	  50	| 2026-01-12	 |
|Fila 4 				   |    99	 | 	  30    | 2026-01-15     |
|Fila 5					   |    14	 |    50    | 2026-01-18	 |

Nota que en la tabla original los album_id están desordenados (50, 12, 50, 30, 50) porque las filas se guardan conforme los usuarios van agregando música.

## Paso 1: ¿Qué construye el índice por detrás?

Cuando ejecutas CREATE INDEX IF NOT EXISTS idx_user_albums_album_id ON user_albums (album_id);, la base de datos crea una copia pequeña, ordenada y separada que solo guarda el album_id y la dirección exacta de dónde está la fila completa:

|album_id (Ordenado)|	Apunta a la fila|
| ----------------- | ----------------- |
|		12 		    |  →   Fila 2       |
|		30 		    |  →   Fila 4       |
|		50 		    |  →   Fila 1       |
|		50 		    |  →   Fila 3       |
|		50 		    |  →   Fila 5       |

(El IF NOT EXISTS solo sirve como seguro: si el índice ya existía, evita que SQL te marque un error).

## Paso 2: ¿Cómo lo usa una consulta?
Supón que quieres saber todos los usuarios que tienen el álbum 50:
```sql
SELECT * FROM user_albums WHERE album_id = 50;
```
• Sin el índice: El motor empieza en la Fila 1, revisa la 2, la 3, la 4 y la 5. Si tienes 5 millones de registros, tiene que leer los 5 millones para asegurarse de no saltarse ninguno.

• Con el índice:
1. Va a idx_user_albums_album_id. Como los números están ordenados, encuentra el 50 en pocos saltos (sin leer todo).
2. Ve que el 50 apunta únicamente a las Filas 1, 3 y 5.
3. Salta directo a esas tres ubicaciones en la tabla principal, toma los datos (user_id, fecha_agregado) y te los entrega.

### ¿Qué pasa cuando agregas un dato nuevo?
Si mañana el usuario 42 guarda el álbum 12 (INSERT), la base de datos guarda la Fila 6 en la tabla principal y, al mismo tiempo, mete el 12 → Fila 6 en el lugar ordenado que le corresponde dentro del índice.