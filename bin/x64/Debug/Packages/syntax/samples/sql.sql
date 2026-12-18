-- SQL sample
SELECT u.id, COUNT(*) AS total
FROM users u
JOIN orders o ON o.user_id = u.id
WHERE u.created_at > '2024-01-01' AND o.amount >= 10.5
GROUP BY u.id
ORDER BY total DESC;
